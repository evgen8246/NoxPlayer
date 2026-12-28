#include "main_window.hpp"

#include <algorithm>
#include <dwmapi.h>
#include <vector>

#include "window_appearance.hpp"

namespace {
constexpr double kAutoPipOcclusionThreshold = 0.70;

RECT visible_window_rect(HWND w) {
    RECT rc{};
    if (FAILED(DwmGetWindowAttribute(w, DWMWA_EXTENDED_FRAME_BOUNDS, &rc, sizeof(rc))) ||
        rc.right <= rc.left || rc.bottom <= rc.top) {
        GetWindowRect(w, &rc);
    }
    return rc;
}

double window_occluded_fraction(HWND target, HWND overlay) {
    if (!target) return 0.0;
    const RECT target_rc = visible_window_rect(target);
    const double total_w = static_cast<double>(target_rc.right - target_rc.left);
    const double total_h = static_cast<double>(target_rc.bottom - target_rc.top);
    const double total_area = total_w * total_h;
    if (total_area <= 1.0) return 0.0;

    HRGN remaining = CreateRectRgnIndirect(&target_rc);
    if (!remaining) return 0.0;

    const DWORD self_pid = GetCurrentProcessId();
    for (HWND w = GetWindow(target, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) {
        if (w == overlay || !IsWindowVisible(w) || IsIconic(w)) continue;

        DWORD cloaked = 0;
        if (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0) {
            continue;
        }

        const LONG_PTR ex_style = GetWindowLongPtrW(w, GWL_EXSTYLE);
        if ((ex_style & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT)) != 0) continue;

        DWORD pid = 0;
        GetWindowThreadProcessId(w, &pid);
        if (pid == self_pid) continue;

        const RECT other_rc = visible_window_rect(w);
        RECT inter{};
        if (!IntersectRect(&inter, &target_rc, &other_rc)) continue;

        HRGN cut = CreateRectRgnIndirect(&inter);
        if (!cut) continue;
        const int rgn_type = CombineRgn(remaining, remaining, cut, RGN_DIFF);
        DeleteObject(cut);
        if (rgn_type == NULLREGION) {
            DeleteObject(remaining);
            return 1.0;
        }
    }

    double visible_area = 0.0;
    const DWORD bytes = GetRegionData(remaining, 0, nullptr);
    if (bytes > 0) {
        std::vector<BYTE> buf(bytes);
        auto* data = reinterpret_cast<RGNDATA*>(buf.data());
        if (GetRegionData(remaining, bytes, data) > 0) {
            const auto* rects = reinterpret_cast<const RECT*>(data->Buffer);
            for (DWORD i = 0; i < data->rdh.nCount; ++i) {
                visible_area += static_cast<double>(rects[i].right - rects[i].left) *
                                static_cast<double>(rects[i].bottom - rects[i].top);
            }
        }
    }
    DeleteObject(remaining);
    return std::clamp(1.0 - (visible_area / total_area), 0.0, 1.0);
}
// Marks a programmatic mini-window switch so activation and timer messages
// raised by it do not start another one.
class TransitionGuard {
public:
    explicit TransitionGuard(bool& flag) : flag_(flag), previous_(flag) { flag_ = true; }
    ~TransitionGuard() { flag_ = previous_; }
    TransitionGuard(const TransitionGuard&) = delete;
    TransitionGuard& operator=(const TransitionGuard&) = delete;

private:
    bool& flag_;
    bool previous_;
};
} // namespace

// SetTimer restarts a running timer. This is called on every playback update,
// so arming it again would keep it from ever firing while a video plays.
void MainWindow::set_auto_pip_timer(bool enabled) {
    if (enabled == auto_pip_timer_armed_) return;
    auto_pip_timer_armed_ = enabled &&
        SetTimer(hwnd_, kTimerAutoPipCheck, kAutoPipCheckMs, nullptr) != 0;
    if (!enabled) KillTimer(hwnd_, kTimerAutoPipCheck);
}

bool MainWindow::can_enter_auto_pip() const {
    return !pip_transition_ && initialized_ && hwnd_ &&
        config_.always_on_top && mpv_.state().has_media &&
        !picture_in_picture_ && !modal_dialog_open_ && !IsIconic(hwnd_);
}

void MainWindow::apply_window_topmost(bool force) {
    if (!hwnd_) return;
    if (auto_pip_active_ && !mpv_.state().has_media && !pip_transition_) {
        exit_pip(false);
    }
    const HWND foreground = GetForegroundWindow();
    set_auto_pip_timer(picture_in_picture_ ||
        (can_enter_auto_pip() && foreground != hwnd_ && foreground != overlay_.hwnd()));
    const bool topmost = picture_in_picture_;
    if (!force && topmost == window_topmost_) return;
    window_topmost_ = topmost;
    SetWindowPos(hwnd_, topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

bool MainWindow::enter_auto_pip() {
    if (!can_enter_auto_pip()) return false;
    set_auto_pip_timer(false);
    const TransitionGuard guard(pip_transition_);
    auto_pip_restore_fullscreen_ = fullscreen_;
    auto_pip_active_ = true;
    set_picture_in_picture(true, false);
    if (!picture_in_picture_) {
        auto_pip_active_ = false;
        auto_pip_restore_fullscreen_ = false;
    }
    return picture_in_picture_;
}

void MainWindow::exit_pip(bool restore_fullscreen) {
    if (!picture_in_picture_) return;
    const TransitionGuard guard(pip_transition_);
    const bool should_restore_fs = restore_fullscreen && auto_pip_restore_fullscreen_;
    auto_pip_active_ = false;
    auto_pip_restore_fullscreen_ = false;
    set_picture_in_picture(false, false);
    if (should_restore_fs && !fullscreen_) toggle_fullscreen();
}

// Close button of the mini window: go to the taskbar, restoring to the full window.
void MainWindow::minimize_from_pip() {
    if (!picture_in_picture_) return;
    const bool was_maximized = (pip_restore_.showCmd == SW_SHOWMAXIMIZED);
    auto_pip_active_ = false;
    auto_pip_restore_fullscreen_ = false;
    picture_in_picture_ = false;
    // Minimize first via placement so the restored full window never flashes on screen.
    WINDOWPLACEMENT minimized = pip_restore_;
    minimized.showCmd = SW_SHOWMINNOACTIVE;
    if (was_maximized) minimized.flags |= WPF_RESTORETOMAXIMIZED;
    SetWindowPlacement(hwnd_, &minimized);
    apply_window_topmost(true);
    sync_overlay_state();
}

void MainWindow::set_always_on_top(bool enabled, bool show_osd) {
    config_.always_on_top = enabled;
    if (!enabled) {
        set_auto_pip_timer(false);
        if (auto_pip_active_) exit_pip(true);
    }
    apply_window_topmost(true);
    if (show_osd) {
        overlay_.show_osd(enabled
            ? L"Мини-окно при переключении: вкл."
            : L"Мини-окно при переключении: выкл.");
    }
}

void MainWindow::check_pip_window() {
    if (picture_in_picture_) {
        const HWND hud = overlay_.hwnd();
        if (pip_transition_ || modal_dialog_open_ || !hud || IsIconic(hwnd_)) return;

        // A foreground switch can leave another window between the HUD and video.
        // Only repair that gap, leaving windows above the entire player alone.
        const RECT bounds = visible_window_rect(hwnd_);
        for (HWND w = GetWindow(hud, GW_HWNDNEXT); w && w != hwnd_; w = GetWindow(w, GW_HWNDNEXT)) {
            if (!IsWindowVisible(w) || IsIconic(w) || GetWindow(w, GW_OWNER) == hwnd_) continue;
            RECT overlap{};
            const RECT other = visible_window_rect(w);
            if (!IntersectRect(&overlap, &bounds, &other)) continue;
            DWORD cloaked = 0;
            if (SUCCEEDED(DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked) continue;
            SetWindowPos(hwnd_, hud, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            break;
        }
        return;
    }
    if (!can_enter_auto_pip()) return;
    const HWND fg = GetForegroundWindow();
    if (fg == hwnd_ || fg == overlay_.hwnd()) return;
    if (window_occluded_fraction(hwnd_, overlay_.hwnd()) < kAutoPipOcclusionThreshold) return;
    enter_auto_pip();
}

void MainWindow::update_auto_pip_on_activate(bool active, HWND other_hwnd) {
    if (pip_transition_ || !initialized_ || !hwnd_) return;

    if (!active) {
        if (!can_enter_auto_pip()) return;
        DWORD other_pid = 0;
        if (other_hwnd) GetWindowThreadProcessId(other_hwnd, &other_pid);
        if (other_hwnd == overlay_.hwnd() || other_pid == GetCurrentProcessId()) return;

        if (window_occluded_fraction(hwnd_, overlay_.hwnd()) >= kAutoPipOcclusionThreshold) {
            enter_auto_pip();
        } else {
            set_auto_pip_timer(true);
        }
    } else {
        set_auto_pip_timer(picture_in_picture_);
        if (auto_pip_active_) {
            // Clicking/dragging/resizing the mini-window should not unexpectedly expand it.
            if (in_size_move_ || (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) return;
            exit_pip(true);
        }
    }
}

void MainWindow::toggle_always_on_top() {
    set_always_on_top(!config_.always_on_top, true);
}

void MainWindow::set_picture_in_picture(bool enabled, bool show_osd) {
    if (!hwnd_ || picture_in_picture_ == enabled) return;
    if (enabled) {
        MONITORINFO monitor{sizeof(monitor)};
        if (!GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor)) return;
        if (fullscreen_) toggle_fullscreen();
        if (!GetWindowPlacement(hwnd_, &pip_restore_)) return;

        picture_in_picture_ = true;
        if (IsZoomed(hwnd_) || IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
        overlay_.set_playlist_open(false);
        const RECT& work = monitor.rcWork;
        const UINT dpi = GetDpiForWindow(hwnd_);
        const int margin = MulDiv(16, dpi, 96);
        const int width = std::min(MulDiv(480, dpi, 96), static_cast<int>(work.right - work.left));
        const int height = std::min(MulDiv(270, dpi, 96), static_cast<int>(work.bottom - work.top));
        if (!SetWindowPos(hwnd_, HWND_TOPMOST,
                         std::max(work.left, work.right - width - margin),
                         std::max(work.top, work.bottom - height - margin), width, height,
                         SWP_NOACTIVATE)) {
            picture_in_picture_ = false;
            SetWindowPlacement(hwnd_, &pip_restore_);
            return;
        }
    } else {
        picture_in_picture_ = false;
        auto_pip_active_ = false;
        auto_pip_restore_fullscreen_ = false;
        SetWindowPlacement(hwnd_, &pip_restore_);
        apply_window_topmost(true);
    }
    sync_overlay_state();
    overlay_.sync_bounds_to_owner();
    show_hud_temporarily();
    if (show_osd)
        overlay_.show_osd(enabled ? L"Окно в окне (I)" : L"Обычное окно");
}

void MainWindow::toggle_fullscreen() {
    if (picture_in_picture_) set_picture_in_picture(false, false);
    const DWORD style = static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_STYLE));

    if (!fullscreen_) {
        fs_restore_maximized_ = (IsZoomed(hwnd_) != FALSE);
        GetWindowPlacement(hwnd_, &prev_placement_);
        MONITORINFO mi{sizeof(mi)};
        if (!GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY), &mi)) return;

        fullscreen_ = true;
        SetWindowLongW(hwnd_, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
        SetWindowPos(hwnd_, HWND_TOP,
                     mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    } else {
        fullscreen_ = false;
        SetWindowLongW(hwnd_, GWL_STYLE, style | WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU);
        const bool topmost = picture_in_picture_;
        window_topmost_ = topmost;
        const HWND z_order = topmost ? HWND_TOPMOST : HWND_NOTOPMOST;
        if (fs_restore_maximized_) {
            fs_restore_maximized_ = false;
            ShowWindow(hwnd_, SW_MAXIMIZE);
            // The window never stopped being maximized, so Windows keeps the
            // fullscreen size unless it is moved back to the work area.
            MONITORINFO mi{sizeof(mi)};
            if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) {
                SetWindowPos(hwnd_, nullptr, mi.rcWork.left, mi.rcWork.top,
                             mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top,
                             SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
            }
        } else {
            // Placement uses workspace coordinates, so it must be restored with
            // SetWindowPlacement: SetWindowPos shifts the window when the
            // taskbar is on the top or left edge.
            SetWindowPlacement(hwnd_, &prev_placement_);
        }
        SetWindowPos(hwnd_, z_order, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    set_window_corners(hwnd_, !fullscreen_ && !IsZoomed(hwnd_));
    sync_overlay_state();
    overlay_.sync_bounds_to_owner();
}
