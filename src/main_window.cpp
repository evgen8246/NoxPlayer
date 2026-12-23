#include "main_window.hpp"

#include <algorithm>
#include <cstdlib>
#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include "startup_clock.hpp"
#include "window_appearance.hpp"
#include "playback_options.hpp"
#include "../resources/resource.h"

namespace {
constexpr wchar_t kMainClassName[] = L"MiniPlayerMainWindowClass";
constexpr DWORD kDwmExtendedFrameBounds = 9;
constexpr DWORD kDwmCloaked = 14;
constexpr DWORD kDwmImmersiveDarkMode = 20;
constexpr DWORD kDwmBorderColor = 34;
constexpr DWORD kDwmColorNone = 0xFFFFFFFE;
constexpr double kAutoPipOcclusionThreshold = 0.70;

RECT visible_window_rect(HWND w) {
    RECT rc{};
    if (FAILED(DwmGetWindowAttribute(w, kDwmExtendedFrameBounds, &rc, sizeof(rc))) ||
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
        if (SUCCEEDED(DwmGetWindowAttribute(w, kDwmCloaked, &cloaked, sizeof(cloaked))) && cloaked != 0) {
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
}

MainWindow::~MainWindow() {
    if (hwnd_) DestroyWindow(hwnd_);
}

bool MainWindow::create(HINSTANCE hInstance, int nCmdShow) {
    startup_.entry = startup_ms();
    config_.load();
    overlay_.recent.load();
    startup_.settings = startup_ms();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &MainWindow::wnd_proc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kMainClassName;
    RegisterClassExW(&wc);
    startup_.registration = startup_ms();

    hwnd_ = CreateWindowExW(
        WS_EX_ACCEPTFILES,
        kMainClassName,
        L"NoxPlayer",
        WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU,
        config_.win_x, config_.win_y, config_.win_w, config_.win_h,
        nullptr,
        nullptr,
        hInstance,
        this
    );
    if (!hwnd_) return false;
    startup_.owner = startup_ms();

    const BOOL dark_mode = TRUE;
    DwmSetWindowAttribute(hwnd_, kDwmImmersiveDarkMode, &dark_mode, sizeof(dark_mode));
    const DWORD no_border = kDwmColorNone;
    DwmSetWindowAttribute(hwnd_, kDwmBorderColor, &no_border, sizeof(no_border));
    const MARGINS margins{0, 0, 0, 0};
    DwmExtendFrameIntoClientArea(hwnd_, &margins);
    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    startup_.frame = startup_ms();
    if (!overlay_.create(hInstance, hwnd_)) return false;
    startup_.overlay = startup_ms();
    wire_callbacks();
    std::promise<void> shown;
    const FirstPaint paint{shown.get_future().share()};
    overlay_.begin_graphics(kMsgGraphicsReady, paint);
    startup_.workers = startup_ms();
    ShowWindow(hwnd_, config_.maximized ? SW_SHOWMAXIMIZED : nCmdShow);
    set_window_corners(hwnd_, IsZoomed(hwnd_) ? 0 : kPlayerCornerRadiusDip);
    startup_.shown = startup_ms();
    UpdateWindow(hwnd_);
    startup_.window = startup_ms();
    shown.set_value();
    if (config_.always_on_top) set_always_on_top(true, false);
    overlay_.sync_bounds_to_owner();

    import_worker_.start([hwnd = hwnd_] { PostMessageW(hwnd, kMsgImportReady, 0, 0); });
    ipc_bridge_.start_server(hwnd_, kMsgIpcOpenStream);
    return true;
}

void MainWindow::finish_engine_startup() {
    if (initialized_ || startup_failed_) return;
    if (!mpv_.finish_init([hwnd = hwnd_] {
        return PostMessageW(hwnd, kMsgMpvWakeup, 0, 0) != FALSE;
    })) {
        startup_failed_ = true;
        MessageBoxW(hwnd_, L"Не удалось запустить видеодвижок. Проверьте libmpv-2.dll рядом с NoxPlayer.exe.",
                    L"NoxPlayer", MB_OK | MB_ICONERROR);
        DestroyWindow(hwnd_);
        return;
    }
    initialized_ = true;
    if (startup_.hud >= 0) mpv_.log_startup(startup_);
    apply_playback_settings();

    // A folder import or URL dialog can finish before the engine. Play only
    // the current selection, even if it changed several times during startup.
    if (!playlist_.empty()) load_current_playlist_item();
    open_pending_streams();
}

void MainWindow::persist_current_media() {
    if (!current_local_.empty() && mpv_.state().has_media) {
        overlay_.recent.remember(current_local_, mpv_.state().time_pos, mpv_.state().duration);
        mpv_.write_watch_later();
    }
}

void MainWindow::shutdown() {
    KillTimer(hwnd_, kTimerHideHud);
    KillTimer(hwnd_, kTimerAutoPipCheck);
    ensure_cursor_visible();
    if (initialized_) {
        persist_current_media();
        capture_normal_window_rect();
        config_.save();
        initialized_ = false;
    }
    overlay_.invalidate_visual_cache();
    ipc_bridge_.stop_server();
    import_worker_.shutdown();
    thumb_gen_.shutdown();
    smtc_.shutdown();
    taskbar_.shutdown();
    mpv_.shutdown();
    overlay_.destroy();
}

int MainWindow::run_message_loop() {
    MSG msg{};
    BOOL result;
    while ((result = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return result < 0 ? 1 : static_cast<int>(msg.wParam);
}

void MainWindow::ensure_cursor_visible() {
    if (cursor_hidden_) {
        ShowCursor(TRUE);
        cursor_hidden_ = false;
    }
}

void MainWindow::note_pointer_movement() {
    POINT position{};
    if (modal_dialog_open_ || !GetCursorPos(&position)) return;
    if (std::abs(position.x - last_mouse_pos_.x) < 2 &&
        std::abs(position.y - last_mouse_pos_.y) < 2) return;
    last_mouse_pos_ = position;
    show_hud_temporarily();
}

void MainWindow::show_hud_temporarily() {
    ensure_cursor_visible();
    if (!overlay_.is_hud_visible()) {
        overlay_.set_hud_visible(true);
    }
    KillTimer(hwnd_, kTimerHideHud);
    if (!modal_dialog_open_ && !overlay_.is_cursor_over_controls() && !overlay_.has_open_popup()) {
        SetTimer(hwnd_, kTimerHideHud, kHudHideMs, nullptr);
    }
}

void MainWindow::hide_hud_and_cursor() {
    KillTimer(hwnd_, kTimerHideHud);
    if (overlay_.is_home() || modal_dialog_open_ || overlay_.is_cursor_over_controls() || overlay_.has_open_popup()) return;

    const HWND fg = GetForegroundWindow();
    if (fg != hwnd_ && fg != overlay_.hwnd()) {
        ensure_cursor_visible();
        return;
    }

    POINT cursor_pt{};
    RECT win_rc{};
    if (!GetCursorPos(&cursor_pt) || !GetWindowRect(hwnd_, &win_rc) || !PtInRect(&win_rc, cursor_pt)) {
        ensure_cursor_visible();
        return;
    }

    last_mouse_pos_ = cursor_pt;
    overlay_.set_hud_visible(false);
    if (!cursor_hidden_) {
        ShowCursor(FALSE);
        cursor_hidden_ = true;
    }
}

bool MainWindow::should_be_topmost() const {
    return picture_in_picture_;
}

void MainWindow::apply_window_topmost(bool force) {
    if (!hwnd_) return;
    if (auto_pip_active_ && !mpv_.state().has_media && !pip_transition_) {
        auto_pip_active_ = false;
        auto_pip_restore_fullscreen_ = false;
        set_picture_in_picture(false, false);
    }
    if (config_.always_on_top && mpv_.state().has_media && !picture_in_picture_) {
        SetTimer(hwnd_, kTimerAutoPipCheck, kAutoPipCheckMs, nullptr);
    } else if (!config_.always_on_top || !mpv_.state().has_media || picture_in_picture_) {
        KillTimer(hwnd_, kTimerAutoPipCheck);
    }
    const bool topmost = should_be_topmost();
    if (!force && topmost == window_topmost_) return;
    window_topmost_ = topmost;
    SetWindowPos(hwnd_, topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

void MainWindow::set_always_on_top(bool enabled, bool show_osd) {
    config_.always_on_top = enabled;
    if (!enabled) {
        KillTimer(hwnd_, kTimerAutoPipCheck);
    }
    if (!enabled && auto_pip_active_) {
        const bool restore_fs = auto_pip_restore_fullscreen_;
        auto_pip_active_ = false;
        auto_pip_restore_fullscreen_ = false;
        set_picture_in_picture(false, false);
        if (restore_fs && !fullscreen_) toggle_fullscreen();
    }
    apply_window_topmost(true);
    if (show_osd) {
        overlay_.show_osd(enabled
            ? L"Мини-окно при переключении: вкл."
            : L"Мини-окно при переключении: выкл.");
    }
}

void MainWindow::try_enter_auto_pip() {
    if (pip_transition_ || !initialized_ || !hwnd_ ||
        !config_.always_on_top || !mpv_.state().has_media ||
        picture_in_picture_ || modal_dialog_open_ || IsIconic(hwnd_)) {
        return;
    }

    const HWND fg = GetForegroundWindow();
    if (fg == hwnd_ || fg == overlay_.hwnd()) {
        return;
    }

    if (window_occluded_fraction(hwnd_, overlay_.hwnd()) < kAutoPipOcclusionThreshold) {
        return;
    }

    KillTimer(hwnd_, kTimerAutoPipCheck);
    pip_transition_ = true;
    auto_pip_restore_fullscreen_ = fullscreen_;
    auto_pip_active_ = true;
    set_picture_in_picture(true, false);
    if (!picture_in_picture_) {
        auto_pip_active_ = false;
        auto_pip_restore_fullscreen_ = false;
    }
    pip_transition_ = false;
}

void MainWindow::update_auto_pip_on_activate(bool active, HWND other_hwnd) {
    if (pip_transition_ || !initialized_ || !hwnd_) return;

    if (!active) {
        if (!config_.always_on_top || !mpv_.state().has_media ||
            picture_in_picture_ || modal_dialog_open_ || IsIconic(hwnd_)) {
            return;
        }
        DWORD other_pid = 0;
        if (other_hwnd) GetWindowThreadProcessId(other_hwnd, &other_pid);
        if (other_hwnd == overlay_.hwnd() || other_pid == GetCurrentProcessId()) {
            return;
        }

        if (window_occluded_fraction(hwnd_, overlay_.hwnd()) >= kAutoPipOcclusionThreshold) {
            try_enter_auto_pip();
        } else {
            SetTimer(hwnd_, kTimerAutoPipCheck, kAutoPipCheckMs, nullptr);
        }
    } else {
        KillTimer(hwnd_, kTimerAutoPipCheck);
        if (auto_pip_active_) {
            // Clicking/dragging/resizing the mini-window should not unexpectedly expand it.
            if (in_size_move_ || (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0) {
                return;
            }
            pip_transition_ = true;
            const bool restore_fs = auto_pip_restore_fullscreen_;
            auto_pip_active_ = false;
            auto_pip_restore_fullscreen_ = false;
            set_picture_in_picture(false, false);
            if (restore_fs && !fullscreen_) toggle_fullscreen();
            pip_transition_ = false;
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
        const bool topmost = should_be_topmost();
        window_topmost_ = topmost;
        const HWND z_order = topmost ? HWND_TOPMOST : HWND_NOTOPMOST;
        if (fs_restore_maximized_) {
            fs_restore_maximized_ = false;
            ShowWindow(hwnd_, SW_MAXIMIZE);
            SetWindowPos(hwnd_, z_order, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        } else {
            const RECT& r = prev_placement_.rcNormalPosition;
            SetWindowPos(hwnd_, z_order, r.left, r.top,
                         r.right - r.left, r.bottom - r.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    }
    set_window_corners(hwnd_, fullscreen_ || IsZoomed(hwnd_) ? 0 : kPlayerCornerRadiusDip);
    sync_overlay_state();
    overlay_.sync_bounds_to_owner();
}

void MainWindow::capture_normal_window_rect() {
    WINDOWPLACEMENT wp{sizeof(wp)};
    if (picture_in_picture_ || GetWindowPlacement(hwnd_, &wp)) {
        if (picture_in_picture_) wp = pip_restore_;
        config_.win_x = wp.rcNormalPosition.left;
        config_.win_y = wp.rcNormalPosition.top;
        config_.win_w = wp.rcNormalPosition.right - wp.rcNormalPosition.left;
        config_.win_h = wp.rcNormalPosition.bottom - wp.rcNormalPosition.top;
        config_.maximized = (wp.showCmd == SW_SHOWMAXIMIZED);
    }
    config_.volume = mpv_.state().volume;
    config_.speed = clamp_playback_speed(mpv_.state().speed);
}

LRESULT CALLBACK MainWindow::wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    MainWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<MainWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<MainWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self && msg == WM_NCDESTROY) {
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        self->hwnd_ = nullptr;
    } else if (self) {
        return self->handle_message(msg, wp, lp);
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT MainWindow::handle_message(UINT msg, WPARAM wp, LPARAM lp) {
    if (taskbar_.taskbar_created_msg() != 0 && msg == taskbar_.taskbar_created_msg()) {
        taskbar_.on_taskbar_created();
        sync_overlay_state();
        return 0;
    }

    switch (msg) {
        case kMsgEngineReady:
            finish_engine_startup();
            return 0;

        case kMsgGraphicsReady:
            overlay_.finish_graphics();
            startup_.hud = startup_ms();
            show_hud_temporarily();
            if (!engine_started_) {
                engine_started_ = true;
                std::promise<void> ready;
                ready.set_value();
                mpv_.begin_init(hwnd_, kMsgEngineReady, {ready.get_future().share()});
            }
            if (initialized_) mpv_.log_startup(startup_);
            return 0;

        case kMsgSystemMedia:
            taskbar_.init(hwnd_);
            smtc_.init(hwnd_, kMsgSmtcAction, kMsgSmtcSeek);
            sync_overlay_state();
            return 0;

        case kMsgMpvWakeup:
            mpv_.process_events();
            return 0;

        case kMsgSmtcAction:
            handle_smtc_action(static_cast<SmtcAction>(wp));
            return 0;

        case kMsgSmtcSeek: {
            const double sec = static_cast<double>(wp) / 1000.0;
            mpv_.seek_absolute(sec);
            return 0;
        }

        case kMsgImportReady:
            for (const auto& result : import_worker_.take_ready()) apply_import(result);
            return 0;

        case kMsgThumbReady:
            overlay_.refresh_preview_thumbnail();
            return 0;

        case kMsgIpcOpenStream:
            if (initialized_) open_pending_streams();
            return 0;

        case WM_NCCALCSIZE:
            if (wp == TRUE) {
                if (IsZoomed(hwnd_) && !fullscreen_) {
                    auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lp);
                    MONITORINFO mi{sizeof(mi)};
                    if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) {
                        params->rgrc[0] = mi.rcWork;
                    }
                }
                return 0;
            }
            break;

        case WM_NCPAINT:
            return 0;

        case WM_NCACTIVATE:
            return TRUE;

        case WM_TIMER:
            if (wp == kTimerHideHud) {
                hide_hud_and_cursor();
                return 0;
            }
            if (wp == kTimerAutoPipCheck) {
                try_enter_auto_pip();
                return 0;
            }
            break;

        case WM_ACTIVATE: {
            const bool active = LOWORD(wp) != WA_INACTIVE;
            if (!active) {
                KillTimer(hwnd_, kTimerHideHud);
                ensure_cursor_visible();
            }
            update_auto_pip_on_activate(active, reinterpret_cast<HWND>(lp));
            break;
        }

        case WM_ENTERSIZEMOVE:
            in_size_move_ = true;
            break;

        case WM_EXITSIZEMOVE:
            in_size_move_ = false;
            break;

        case WM_SYSCOMMAND:
            if (picture_in_picture_ && (wp & 0xfff0) == SC_MAXIMIZE) {
                set_picture_in_picture(false);
                return 0;
            }
            if ((wp & 0xfff0) == SC_MINIMIZE &&
                config_.always_on_top && mpv_.state().has_media && !mpv_.state().paused && !picture_in_picture_) {
                KillTimer(hwnd_, kTimerAutoPipCheck);
                pip_transition_ = true;
                auto_pip_restore_fullscreen_ = fullscreen_;
                auto_pip_active_ = true;
                set_picture_in_picture(true, false);
                if (!picture_in_picture_) {
                    auto_pip_active_ = false;
                    auto_pip_restore_fullscreen_ = false;
                    pip_transition_ = false;
                    break;
                }
                pip_transition_ = false;
                return 0;
            }
            break;

        case WM_GETMINMAXINFO: {
            auto* limits = reinterpret_cast<MINMAXINFO*>(lp);
            const UINT dpi = GetDpiForWindow(hwnd_);
            limits->ptMinTrackSize.x = MulDiv(picture_in_picture_ ? 420 : 480, dpi ? dpi : 96, 96);
            limits->ptMinTrackSize.y = MulDiv(picture_in_picture_ ? 200 : 320, dpi ? dpi : 96, 96);
            return 0;
        }

        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) {
                const bool maximized = IsZoomed(hwnd_) != FALSE;
                overlay_.update_state(fullscreen_, maximized, picture_in_picture_);
                set_window_corners(hwnd_, fullscreen_ || maximized ? 0 : kPlayerCornerRadiusDip);
            }
            [[fallthrough]];
        case WM_MOVE:
            // Initial placement is synchronized once after showing the owner.
            if (startup_.window >= 0) overlay_.sync_bounds_to_owner();
            return 0;

        case WM_DPICHANGED: {
            const float new_dpi = static_cast<float>(HIWORD(wp));
            if (const auto* suggested = reinterpret_cast<const RECT*>(lp)) {
                SetWindowPos(hwnd_, nullptr,
                             suggested->left, suggested->top,
                             suggested->right - suggested->left,
                             suggested->bottom - suggested->top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            set_window_corners(hwnd_, fullscreen_ || IsZoomed(hwnd_) ? 0 : kPlayerCornerRadiusDip);
            overlay_.set_dpi(new_dpi);
            overlay_.sync_bounds_to_owner();
            return 0;
        }

        case WM_MOUSEMOVE:
            note_pointer_movement();
            return 0;

        case WM_LBUTTONDBLCLK:
            if (!modal_dialog_open_ && !overlay_.is_home()) toggle_fullscreen();
            return 0;

        case WM_MOUSEWHEEL:
            handle_mouse_wheel(wp);
            return 0;

        case WM_KEYDOWN:
            if (handle_key_down(wp, lp)) return 0;
            break;

        case WM_DROPFILES: {
            HDROP drop = reinterpret_cast<HDROP>(wp);
            const UINT count = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
            std::vector<std::wstring> dropped;
            for (UINT i = 0; i < count; ++i) {
                const UINT len = DragQueryFileW(drop, i, nullptr, 0);
                if (!len) continue;
                std::wstring path(len + 1, L'\0');
                if (DragQueryFileW(drop, i, path.data(), len + 1) != len) continue;
                path.resize(len);
                dropped.push_back(std::move(path));
            }
            DragFinish(drop);
            if (!dropped.empty()) open_files(dropped, (GetKeyState(VK_CONTROL) & 0x8000) != 0);
            return 0;
        }

        case WM_DESTROY:
            shutdown();
            PostQuitMessage(startup_failed_ ? 1 : 0);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}
