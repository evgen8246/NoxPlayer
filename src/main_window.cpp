#include "main_window.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>
#include <dwmapi.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>

#include "startup_clock.hpp"
#include "window_appearance.hpp"
#include "window_geometry.hpp"
#include "playback_options.hpp"
#include "../resources/resource.h"

MainWindow::~MainWindow() {
    if (hwnd_) DestroyWindow(hwnd_);
    // Finish background teardown after the native window has been destroyed.
    ipc_bridge_.stop_server();
    overlay_.destroy();
    queue_.shutdown();
    thumb_gen_.shutdown();
    mpv_.shutdown();
}

bool MainWindow::create(HINSTANCE hInstance) {
    startup_.entry = startup_ms();
    config_.load();
    recent_.load();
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
    wc.lpszClassName = kClassName;
    RegisterClassExW(&wc);
    startup_.registration = startup_ms();

    hwnd_ = CreateWindowExW(
        WS_EX_ACCEPTFILES,
        kClassName,
        L"NoxPlayer",
        WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU,
        CW_USEDEFAULT, CW_USEDEFAULT, 1280, 720,
        nullptr,
        nullptr,
        hInstance,
        this
    );
    if (!hwnd_) return false;
    restore_window_position();
    startup_.owner = startup_ms();

    const BOOL dark_mode = TRUE;
    DwmSetWindowAttribute(hwnd_, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark_mode, sizeof(dark_mode));
    const DWORD no_border = DWMWA_COLOR_NONE;
    DwmSetWindowAttribute(hwnd_, DWMWA_BORDER_COLOR, &no_border, sizeof(no_border));
    const MARGINS margins{0, 0, 0, 0};
    DwmExtendFrameIntoClientArea(hwnd_, &margins);
    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    startup_.frame = startup_ms();
    if (!overlay_.create(hInstance, hwnd_)) return false;
    startup_.overlay = startup_ms();
    wire_callbacks();
    overlay_.begin_graphics(kMsgGraphicsReady);
    startup_.workers = startup_ms();
    ShowWindow(hwnd_, SW_SHOWNORMAL);
    // A shortcut can override the first ShowWindow call.
    if (IsZoomed(hwnd_) || IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    set_window_corners(hwnd_, !IsZoomed(hwnd_));
    startup_.shown = startup_ms();
    UpdateWindow(hwnd_);
    startup_.window = startup_ms();
    if (config_.always_on_top) set_always_on_top(true, false);
    overlay_.sync_bounds_to_owner();

    queue_.start([hwnd = hwnd_] { PostMessageW(hwnd, kMsgImportReady, 0, 0); });
    ipc_bridge_.start_server(hwnd_, kMsgIpcOpenStream);
    instance_.publish(hwnd_);
    return true;
}

// Settings hold GetWindowPlacement coordinates (relative to the work area), so
// they are applied the same way. CreateWindowExW would read them as screen
// coordinates and shift the window past a top or left taskbar.
void MainWindow::restore_window_position() {
    WINDOWPLACEMENT placement{sizeof(placement)};
    if (!GetWindowPlacement(hwnd_, &placement)) return;
    const bool has_position = config_.win_x != CW_USEDEFAULT && config_.win_y != CW_USEDEFAULT;
    // Bound corrupt coordinates before passing them to Windows.
    POINT point = has_position ? POINT{std::clamp(config_.win_x, -1000000, 1000000),
                                       std::clamp(config_.win_y, -1000000, 1000000)}
                               : POINT{placement.rcNormalPosition.left, placement.rcNormalPosition.top};
    const HMONITOR monitor = MonitorFromPoint(point, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{sizeof(info)};
    if (!GetMonitorInfoW(monitor, &info)) return;
    UINT dpi_x = 96, dpi_y = 96;
    if (FAILED(GetDpiForMonitor(monitor, MDT_EFFECTIVE_DPI, &dpi_x, &dpi_y))) dpi_x = 96;
    // WINDOWPLACEMENT uses workspace coordinates for this window style.
    const int offset_x = info.rcWork.left - info.rcMonitor.left;
    const int offset_y = info.rcWork.top - info.rcMonitor.top;
    const WindowBounds work{info.rcWork.left - offset_x, info.rcWork.top - offset_y,
                            info.rcWork.right - info.rcWork.left, info.rcWork.bottom - info.rcWork.top};
    const auto bounds = fit_window_bounds({static_cast<int>(point.x), static_cast<int>(point.y),
                                           config_.win_w, config_.win_h}, work, dpi_x);
    placement.showCmd = SW_HIDE;
    placement.rcNormalPosition = {bounds.x, bounds.y, bounds.x + bounds.width, bounds.y + bounds.height};
    SetWindowPlacement(hwnd_, &placement);
}

void MainWindow::open_launch_inputs(const std::vector<std::wstring>& inputs) {
    queue_.open_launch(inputs, GetTickCount64());
}

void MainWindow::finish_engine_startup() {
    if (playback_.ready() || startup_failed_) return;
    if (!mpv_.finish_init([hwnd = hwnd_] {
        return PostMessageW(hwnd, kMsgMpvWakeup, 0, 0) != FALSE;
    })) {
        startup_failed_ = true;
        MessageBoxW(hwnd_, L"Не удалось запустить видеодвижок. Проверьте libmpv-2.dll рядом с NoxPlayer.exe.",
                    L"NoxPlayer", MB_OK | MB_ICONERROR);
        DestroyWindow(hwnd_);
        return;
    }
    overlay_.enable_home_frames();
    mpv_.log_startup(startup_);
    apply_playback_settings();

    playback_.engine_ready();
    open_pending_streams();
}

void MainWindow::shutdown() {
    instance_.retract(hwnd_);
    KillTimer(hwnd_, kTimerHideHud);
    set_auto_pip_timer(false);
    ensure_cursor_visible();
    if (playback_.ready()) {
        playback_.shutdown();
        capture_normal_window_rect();
        config_.save();
    }
    overlay_.invalidate_visual_cache();
    ipc_bridge_.request_stop();
    smtc_.shutdown();
    taskbar_.shutdown();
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

void MainWindow::capture_normal_window_rect() {
    RECT bounds{};
    if (modes_.normal_bounds(hwnd_, bounds)) {
        config_.win_x = bounds.left;
        config_.win_y = bounds.top;
        config_.win_w = bounds.right - bounds.left;
        config_.win_h = bounds.bottom - bounds.top;
    }
}

void MainWindow::handle_drop(HDROP drop) {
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
            // The interface comes first: loading libmpv would compete with
            // the graphics driver for the Windows loader lock.
            mpv_.begin_init(hwnd_, kMsgEngineReady);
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
            playback_.dispatch(static_cast<SmtcAction>(wp));
            return 0;

        case kMsgSmtcSeek: {
            const double sec = static_cast<double>(wp) / 1000.0;
            mpv_.seek_absolute(sec);
            return 0;
        }

        case kMsgImportReady:
            for (auto& result : queue_.take_ready()) apply_import(std::move(result));
            return 0;

        case kMsgThumbReady:
            overlay_.refresh_preview_thumbnail();
            return 0;

        case kMsgIpcOpenStream:
            if (playback_.ready()) open_pending_streams();
            return 0;

        case WM_NCCALCSIZE:
            if (wp == TRUE) {
                if (IsZoomed(hwnd_) && !modes_.fullscreen()) {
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
                check_pip_window();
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
            if (modes_.pip() && (wp & 0xfff0) == SC_MAXIMIZE) {
                set_picture_in_picture(false);
                return 0;
            }
            if ((wp & 0xfff0) == SC_MINIMIZE && !mpv_.state().paused && enter_auto_pip()) {
                return 0;
            }
            break;

        case WM_GETMINMAXINFO: {
            auto* limits = reinterpret_cast<MINMAXINFO*>(lp);
            const UINT dpi = GetDpiForWindow(hwnd_);
            limits->ptMinTrackSize.x = MulDiv(modes_.pip() ? 420 : 800, dpi ? dpi : 96, 96);
            limits->ptMinTrackSize.y = MulDiv(modes_.pip() ? 200 : 500, dpi ? dpi : 96, 96);
            // Windows maximizes a window without a caption over the whole
            // monitor, which hides the taskbar. Keep it inside the work area.
            MONITORINFO mi{sizeof(mi)};
            if (!modes_.fullscreen() && GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi)) {
                limits->ptMaxPosition = {mi.rcWork.left - mi.rcMonitor.left, mi.rcWork.top - mi.rcMonitor.top};
                limits->ptMaxSize = {mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top};
                limits->ptMinTrackSize.x = std::min(limits->ptMinTrackSize.x, limits->ptMaxSize.x);
                limits->ptMinTrackSize.y = std::min(limits->ptMinTrackSize.y, limits->ptMaxSize.y);
            }
            return 0;
        }

        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) {
                const bool maximized = IsZoomed(hwnd_) != FALSE;
                overlay_.update_state(modes_.fullscreen(), maximized, modes_.pip());
                set_window_corners(hwnd_, !modes_.fullscreen() && !maximized);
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
            set_window_corners(hwnd_, !modes_.fullscreen() && !IsZoomed(hwnd_));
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

        case WM_COPYDATA: {
            if (!lp) return FALSE;
            const auto inputs = SingleInstance::read(*reinterpret_cast<const COPYDATASTRUCT*>(lp));
            if (!inputs) return FALSE;
            if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
            SetForegroundWindow(hwnd_);
            open_launch_inputs(*inputs);
            return TRUE;
        }

        case WM_DROPFILES:
            handle_drop(reinterpret_cast<HDROP>(wp));
            return 0;

        case WM_ENDSESSION:
            if (wp && (lp & ENDSESSION_CLOSEAPP)) DestroyWindow(hwnd_);
            return 0;

        case WM_DESTROY:
            shutdown();
            PostQuitMessage(startup_failed_ ? 1 : 0);
            return 0;

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}
