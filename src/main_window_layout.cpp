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
    return !pip_transition_ && playback_.ready() && hwnd_ &&
        config_.always_on_top && mpv_.state().has_media &&
        !modes_.pip() && !modal_dialog_open_ && !IsIconic(hwnd_);
}

void MainWindow::apply_window_topmost(bool force) {
    if (!hwnd_) return;
    // Loading the next file temporarily clears has_media. Keep the window
    // mode until playback reports a terminal error or the user restores it.
    const HWND foreground = GetForegroundWindow();
    set_auto_pip_timer(modes_.pip() ||
        (can_enter_auto_pip() && foreground != hwnd_ && foreground != overlay_.hwnd()));
    const bool topmost = modes_.pip();
    const bool actual = (GetWindowLongW(hwnd_, GWL_EXSTYLE) & WS_EX_TOPMOST) != 0;
    if (!force && topmost == actual) return;
    constexpr UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    const HWND hud = overlay_.hwnd();
    if (topmost && !actual && hud && (GetWindowLongW(hud, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
        // Reset a separately promoted HUD before raising the owner and its owned windows together.
        SetWindowPos(hud, HWND_NOTOPMOST, 0, 0, 0, 0, flags);
    }
    SetWindowPos(hwnd_, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, flags);
}

bool MainWindow::enter_auto_pip() {
    if (!can_enter_auto_pip()) return false;
    set_auto_pip_timer(false);
    const TransitionGuard guard(pip_transition_);
    const auto target = modes_.fullscreen() ? WindowModes::Mode::AutoPipFromFullscreen
                                            : WindowModes::Mode::AutoPip;
    enter_pip(target, false);
    return modes_.pip();
}

void MainWindow::exit_pip(bool restore_fullscreen) {
    if (!modes_.pip()) return;
    const TransitionGuard guard(pip_transition_);
    const bool should_restore_fs = restore_fullscreen && modes_.restore_fullscreen();
    set_picture_in_picture(false, false);
    if (should_restore_fs && !modes_.pip() && !modes_.fullscreen()) toggle_fullscreen();
}

// Close button of the mini window: go to the taskbar, restoring to the full window.
void MainWindow::minimize_from_pip() {
    if (!modes_.pip()) return;
    if (!modes_.leave_pip(hwnd_, true)) return;
    apply_window_topmost(true);
    sync_overlay_state();
}

void MainWindow::set_always_on_top(bool enabled, bool show_osd) {
    config_.always_on_top = enabled;
    if (!enabled) {
        set_auto_pip_timer(false);
        if (modes_.automatic()) exit_pip(true);
    }
    apply_window_topmost(true);
    if (show_osd) {
        overlay_.show_osd(enabled
            ? L"Мини-окно при переключении: вкл."
            : L"Мини-окно при переключении: выкл.");
    }
}

void MainWindow::check_pip_window() {
    if (modes_.pip()) {
        const HWND hud = overlay_.hwnd();
        if (pip_transition_ || modal_dialog_open_ || !hud || IsIconic(hwnd_)) return;

        // Restoring a maximized owner can reset its z-order after WM_SIZE.
        if (!(GetWindowLongW(hwnd_, GWL_EXSTYLE) & WS_EX_TOPMOST)) {
            apply_window_topmost();
            return;
        }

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
    if (pip_transition_ || !playback_.ready() || !hwnd_) return;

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
        set_auto_pip_timer(modes_.pip());
        if (modes_.automatic()) {
            // Clicking/dragging/resizing the mini-window should not unexpectedly expand it.
            if (in_size_move_ || (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) return;
            exit_pip(true);
        }
    }
}

void MainWindow::toggle_always_on_top() {
    set_always_on_top(!config_.always_on_top, true);
}

void MainWindow::enter_pip(WindowModes::Mode target, bool show_osd) {
    if (!mpv_.state().has_media) return;
    MONITORINFO monitor{sizeof(monitor)};
    if (!GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &monitor)) return;
    if (modes_.fullscreen()) toggle_fullscreen();
    overlay_.set_playlist_open(false);
    if (!modes_.enter_pip(hwnd_, target, monitor.rcWork)) return;
    sync_overlay_state();
    overlay_.sync_bounds_to_owner();
    show_hud_temporarily();
    if (show_osd) overlay_.show_osd(L"Окно в окне (I)");
}

void MainWindow::set_picture_in_picture(bool enabled, bool show_osd) {
    if (!hwnd_ || modes_.pip() == enabled) return;
    if (enabled) {
        enter_pip(WindowModes::Mode::ManualPip, show_osd);
        return;
    }
    if (!modes_.leave_pip(hwnd_, false)) return;
    apply_window_topmost(true);
    sync_overlay_state();
    overlay_.sync_bounds_to_owner();
    show_hud_temporarily();
    if (show_osd) overlay_.show_osd(L"Обычное окно");
}

void MainWindow::toggle_fullscreen() {
    if (modes_.pip()) set_picture_in_picture(false, false);
    if (!modes_.toggle_fullscreen(hwnd_)) return;
    set_window_corners(hwnd_, !modes_.fullscreen() && !IsZoomed(hwnd_));
    sync_overlay_state();
    overlay_.sync_bounds_to_owner();
}
