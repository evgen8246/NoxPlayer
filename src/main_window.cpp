#include "main_window.hpp"

#include <dwmapi.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <filesystem>
#include <format>

#include "playback_format.hpp"
#include "http_media_url.hpp"
#include "../resources/resource.h"

namespace fs = std::filesystem;

namespace {
constexpr wchar_t kMainClassName[] = L"MiniPlayerMainWindowClass";
}

MainWindow::~MainWindow() {
    if (hwnd_) DestroyWindow(hwnd_);
}

bool MainWindow::create(HINSTANCE hInstance, int nCmdShow) {
    config_.load();

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &MainWindow::wnd_proc;
    wc.hInstance = hInstance;
    wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
    wc.hIconSm = wc.hIcon;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kMainClassName;
    RegisterClassExW(&wc);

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

    const BOOL dark_mode = TRUE;
    DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark_mode, sizeof(dark_mode));
    const DWORD no_border = 0xFFFFFFFE; /* DWMWA_COLOR_NONE */
    DwmSetWindowAttribute(hwnd_, 34 /* DWMWA_BORDER_COLOR */, &no_border, sizeof(no_border));
    const MARGINS margins{0, 0, 0, 0};
    DwmExtendFrameIntoClientArea(hwnd_, &margins);
    SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);

    if (!mpv_.init(hwnd_, [hwnd = hwnd_]() {
        return PostMessageW(hwnd, kMsgMpvWakeup, 0, 0) != FALSE;
    })) {
        return false;
    }

    apply_playback_settings();

    if (!overlay_.create(hInstance, hwnd_)) {
        return false;
    }

    taskbar_.init(hwnd_);
    smtc_.init(hwnd_, kMsgSmtcAction, kMsgSmtcSeek);

    wire_callbacks();
    thumb_gen_.start([hwnd = hwnd_] { PostMessageW(hwnd, kMsgThumbReady, 0, 0); });
    import_worker_.start([hwnd = hwnd_] { PostMessageW(hwnd, kMsgImportReady, 0, 0); });
    ipc_bridge_.start_server(hwnd_, kMsgIpcOpenStream);
    initialized_ = true;
    ShowWindow(hwnd_, config_.maximized ? SW_SHOWMAXIMIZED : nCmdShow);
    UpdateWindow(hwnd_);
    if (config_.always_on_top) set_always_on_top(true, false);
    overlay_.sync_bounds_to_owner();
    show_hud_temporarily();
    return true;
}

void MainWindow::apply_playback_settings() {
    mpv_.set_volume(config_.volume);
    mpv_.set_speed(config_.speed);
    mpv_.set_ram_cache_mb(config_.ram_cache_mb);
}

void MainWindow::wire_callbacks() {
    mpv_.on_state_changed = [this]() { sync_overlay_state(); };
    mpv_.on_playback_error = [this](bool network) {
        overlay_.show_osd(network
            ? L"Не удалось открыть видео. Проверьте ссылку и подключение."
            : L"Не удалось открыть видео.");
    };
    mpv_.on_eof_reached = [this]() {
        if (config_.auto_next && playlist_.next()) {
            load_current_playlist_item();
            mpv_.set_pause(false);
        }
    };

    overlay_.on_open_url = [this]() { open_url_dialog(); };
    overlay_.on_open_settings = [this]() { open_settings_dialog(); };
    overlay_.on_toggle_play = [this]() { mpv_.toggle_pause(); };
    overlay_.on_seek_fraction = [this](double fraction, ScrubPhase phase) {
        if (scrub_throttle_.should_seek(phase)) {
            mpv_.seek_fraction(fraction, phase == ScrubPhase::Commit);
        }
    };
    overlay_.on_request_thumbnail = [this](double seconds) {
        const double dur = mpv_.state().duration;
        if (dur <= 0.0) {
            overlay_.clear_preview_thumbnail();
            return;
        }
        const double clamped_sec = std::clamp(seconds, 0.0, dur);
        if (ThumbFramePtr cached = thumb_gen_.try_get_cached(clamped_sec)) {
            overlay_.set_preview_thumbnail(std::move(cached));
            return;
        }
        overlay_.clear_preview_thumbnail();
        thumb_gen_.request_thumbnail(clamped_sec);
    };

    overlay_.on_select_speed = [this](double speed) {
        mpv_.set_speed(speed);
        config_.speed = clamp_playback_speed(speed);
        overlay_.show_osd(L"Скорость: " + format_speed_chip(speed));
    };
    overlay_.on_select_audio = [this](int64_t id) { mpv_.select_audio_track(id); };
    overlay_.on_select_sub = [this](int64_t id) { mpv_.select_sub_track(id); };
    overlay_.on_add_sub_file = [this]() { open_subtitle_dialog(); };
    overlay_.on_toggle_mute = [this]() { mpv_.toggle_mute(); };
    overlay_.on_toggle_fullscreen = [this]() { toggle_fullscreen(); };
    overlay_.on_minimize = [this]() { ShowWindow(hwnd_, SW_MINIMIZE); };
    overlay_.on_maximize_restore = [this]() {
        if (fullscreen_) {
            toggle_fullscreen();
            return;
        }
        ShowWindow(hwnd_, IsZoomed(hwnd_) ? SW_RESTORE : SW_MAXIMIZE);
    };
    overlay_.on_close = [this]() { PostMessageW(hwnd_, WM_CLOSE, 0, 0); };

    overlay_.on_select_playlist_item = [this](size_t index) {
        if (playlist_.select(index)) {
            load_current_playlist_item();
        }
    };
    overlay_.on_add_playlist_files = [this]() { open_file_dialog(true); };
    overlay_.on_clear_playlist = [this]() {
        import_worker_.cancel();
        playlist_.clear();
        sync_playlist();
        sync_overlay_state();
    };

    overlay_.on_user_activity = [this]() { show_hud_temporarily(); };
    overlay_.on_context_menu = [this](POINT pt) { show_context_menu(pt); };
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

void MainWindow::open_files(const std::vector<std::wstring>& paths, bool append) {
    import_worker_.submit(media::Paths(paths.begin(), paths.end()), append);
}

void MainWindow::apply_import(const media::ImportResult& result) {
    std::vector<std::wstring> files;
    files.reserve(result.files.size());
    for (const auto& file : result.files) files.push_back(file.wstring());
    if (files.empty()) {
        overlay_.show_osd(L"В папке нет доступных видео");
        return;
    }
    if (result.append && !playlist_.empty()) {
        playlist_.append_files(files);
        sync_playlist();
        sync_overlay_state();
        overlay_.show_osd(std::format(L"Добавлено файлов: {}", files.size()));
        return;
    }
    playlist_.set_files(files);
    load_current_playlist_item();
}

void MainWindow::load_current_playlist_item() {
    const auto cur = playlist_.current_path();
    if (!cur.has_value()) return;

    overlay_.clear_preview_thumbnail();
    thumb_gen_.set_media(*cur);

    const auto url = media::parse_http_media_url(*cur);
    mpv_.load_file(*cur, config_.network_disk_cache);
    const std::wstring title = url ? std::wstring(media::url_display_title(*url)) : fs::path(*cur).filename().wstring();
    SetWindowTextW(hwnd_, (title + L" — NoxPlayer").c_str());
    sync_playlist();
    smtc_.update_metadata(title);
    sync_overlay_state();
}

void MainWindow::handle_smtc_action(SmtcAction action) {
    switch (action) {
        case SmtcAction::Play:
            mpv_.set_pause(false);
            break;
        case SmtcAction::Pause:
        case SmtcAction::Stop:
            mpv_.set_pause(true);
            break;
        case SmtcAction::Next:
            if (playlist_.next()) load_current_playlist_item();
            break;
        case SmtcAction::Previous:
            if (playlist_.prev()) load_current_playlist_item();
            break;
    }
}

void MainWindow::sync_playlist() {
    overlay_.update_playlist(playlist_.titles(),
        playlist_.empty() ? -1 : static_cast<int>(playlist_.current_index()));
}

void MainWindow::sync_overlay_state() {
    const PlaybackState& s = mpv_.state();
    OverlayState os{};
    os.paused = s.paused;
    os.muted = s.muted;
    os.fullscreen = fullscreen_;
    os.maximized = (IsZoomed(hwnd_) != FALSE);
    os.time_pos = s.time_pos;
    os.duration = s.duration;
    os.position_frac = (s.duration > 0.0) ? std::clamp(s.time_pos / s.duration, 0.0, 1.0) : 0.0;
    os.volume = s.volume;
    os.speed = s.speed;
    os.title = s.media_title;
    os.audio_tracks = s.audio_tracks;
    os.sub_tracks = s.sub_tracks;
    os.chapters = s.chapters;
    overlay_.update_state(std::move(os));

    taskbar_.update(s.has_media, s.paused, s.time_pos, s.duration);
    smtc_.update_playback(s.has_media, s.paused, playlist_.has_prev(), playlist_.has_next());
    if (!s.media_title.empty()) {
        smtc_.update_metadata(s.media_title);
    }
    smtc_.update_timeline(s.time_pos, s.duration);

    const int64_t cache_pct = std::clamp<int64_t>(s.cache_buffering_state, 0, 100);
    if (s.paused_for_cache) {
        if (!last_paused_for_cache_ || cache_pct != last_cache_percent_) {
            overlay_.show_osd(std::format(L"Буферизация… {}%", cache_pct));
            last_cache_percent_ = cache_pct;
        }
    } else if (last_paused_for_cache_) {
        last_cache_percent_ = -1;
    }
    last_paused_for_cache_ = s.paused_for_cache;
}

void MainWindow::ensure_cursor_visible() {
    if (cursor_hidden_) {
        ShowCursor(TRUE);
        cursor_hidden_ = false;
    }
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
    if (modal_dialog_open_ || overlay_.is_cursor_over_controls() || overlay_.has_open_popup()) return;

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

    last_mouse_pos_ = {-1, -1};
    overlay_.set_hud_visible(false);
    if (!cursor_hidden_) {
        ShowCursor(FALSE);
        cursor_hidden_ = true;
    }
}

void MainWindow::set_always_on_top(bool enabled, bool show_osd) {
    config_.always_on_top = enabled;
    if (hwnd_) {
        SetWindowPos(hwnd_, enabled ? HWND_TOPMOST : HWND_NOTOPMOST,
                     0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (show_osd) {
        overlay_.show_osd(enabled ? L"Поверх всех окон: вкл." : L"Поверх всех окон: выкл.");
    }
}

void MainWindow::toggle_always_on_top() {
    set_always_on_top(!config_.always_on_top, true);
}

void MainWindow::toggle_fullscreen() {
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
        if (fs_restore_maximized_) {
            fs_restore_maximized_ = false;
            ShowWindow(hwnd_, SW_MAXIMIZE);
            SetWindowPos(hwnd_, config_.always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST,
                         0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        } else {
            const RECT& r = prev_placement_.rcNormalPosition;
            SetWindowPos(hwnd_, config_.always_on_top ? HWND_TOPMOST : HWND_NOTOPMOST,
                         r.left, r.top,
                         r.right - r.left, r.bottom - r.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        }
    }
    overlay_.sync_bounds_to_owner();
    sync_overlay_state();
}

void MainWindow::capture_normal_window_rect() {
    WINDOWPLACEMENT wp{sizeof(wp)};
    if (GetWindowPlacement(hwnd_, &wp)) {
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

        case kMsgIpcOpenStream: {
            while (auto req = ipc_bridge_.pop_pending_request()) {
                if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
                SetForegroundWindow(hwnd_);
                import_worker_.cancel();
                overlay_.clear_preview_thumbnail();
                thumb_gen_.set_media(req->url);
                mpv_.load_stream(*req);
                const std::wstring title = !req->title.empty() ? req->title : req->url;
                SetWindowTextW(hwnd_, (title + L" — NoxPlayer").c_str());
                smtc_.update_metadata(title);
                sync_overlay_state();
                overlay_.show_osd(L"Загрузка потока…");
            }
            return 0;
        }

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
            break;

        case WM_ACTIVATE:
            if (LOWORD(wp) == WA_INACTIVE) {
                KillTimer(hwnd_, kTimerHideHud);
                ensure_cursor_visible();
            }
            break;

        case WM_GETMINMAXINFO: {
            auto* limits = reinterpret_cast<MINMAXINFO*>(lp);
            const UINT dpi = GetDpiForWindow(hwnd_);
            limits->ptMinTrackSize.x = MulDiv(480, dpi ? dpi : 96, 96);
            limits->ptMinTrackSize.y = MulDiv(320, dpi ? dpi : 96, 96);
            return 0;
        }

        case WM_MOVE:
        case WM_SIZE:
            overlay_.sync_bounds_to_owner();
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
            overlay_.set_dpi(new_dpi);
            overlay_.sync_bounds_to_owner();
            return 0;
        }

        case WM_MOUSEMOVE: {
            const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            if (pt.x != last_mouse_pos_.x || pt.y != last_mouse_pos_.y) {
                last_mouse_pos_ = pt;
                show_hud_temporarily();
            }
            return 0;
        }

        case WM_MOUSEWHEEL:
            handle_mouse_wheel(wp);
            return 0;

        case WM_KEYDOWN: {
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            const PlaybackState& st = mpv_.state();
            switch (wp) {
                case 'O':
                    if (!ctrl) break;
                    if (!(lp & (1LL << 30))) open_file_dialog((GetKeyState(VK_SHIFT) & 0x8000) != 0);
                    return 0;
                case VK_SPACE:
                    mpv_.toggle_pause();
                    return 0;
                case VK_LEFT:
                    if (ctrl) {
                        mpv_.step_chapter(-1);
                        overlay_.show_osd(L"Предыдущая глава");
                    } else {
                        mpv_.seek_relative(-5.0);
                        overlay_.show_osd(format_seek_osd(-5.0, st.time_pos, st.duration));
                    }
                    return 0;
                case VK_RIGHT:
                    if (ctrl) {
                        mpv_.step_chapter(1);
                        overlay_.show_osd(L"Следующая глава");
                    } else {
                        mpv_.seek_relative(5.0);
                        overlay_.show_osd(format_seek_osd(5.0, st.time_pos, st.duration));
                    }
                    return 0;
                case VK_PRIOR: // PageUp — предыдущий файл
                    if (playlist_.prev()) load_current_playlist_item();
                    return 0;
                case VK_NEXT: // PageDown — следующий файл
                    if (playlist_.next()) load_current_playlist_item();
                    return 0;
                case 'P':
                    overlay_.toggle_playlist();
                    return 0;
                case 'F':
                case VK_F11:
                    toggle_fullscreen();
                    return 0;
                case 'T':
                    if (!ctrl) toggle_always_on_top();
                    return 0;
                case 'M':
                    mpv_.toggle_mute();
                    return 0;
                case VK_ESCAPE:
                    if (overlay_.is_playlist_open()) overlay_.set_playlist_open(false);
                    else if (fullscreen_) toggle_fullscreen();
                    return 0;
                default:
                    break;
            }
            break;
        }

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

        case WM_DESTROY: {
            KillTimer(hwnd_, kTimerHideHud);
            if (cursor_hidden_) {
                ShowCursor(TRUE);
                cursor_hidden_ = false;
            }
            if (initialized_) {
                mpv_.write_watch_later();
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
            PostQuitMessage(0);
            return 0;
        }

        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}
