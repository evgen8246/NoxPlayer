#include "main_window.hpp"

#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>

#include "win_util.hpp"
#include "media_inputs.hpp"
#include "../resources/resource.h"

namespace fs = std::filesystem;

namespace {

constexpr wchar_t kMainClassName[] = L"MiniPlayerMainWindowClass";

constexpr double kZoomPresets[] = {-0.25, 0.0, 0.25, 0.5, 1.0};
constexpr const wchar_t* kZoomLabels[] = {L"75%", L"100% (Обычный)", L"125%", L"150%", L"200%"};

std::vector<std::wstring> parse_multi_select_dialog_buffer(const wchar_t* buf) {
    std::vector<std::wstring> out;
    if (!buf || buf[0] == L'\0') return out;

    const std::wstring first = buf;
    const wchar_t* next = buf + first.size() + 1;
    if (*next == L'\0') {
        out.push_back(first);
        return out;
    }

    const fs::path dir(first);
    while (*next != L'\0') {
        const std::wstring fname = next;
        out.push_back((dir / fname).wstring());
        next += fname.size() + 1;
    }
    return out;
}

} // namespace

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

    if (!mpv_.init(hwnd_, [this]() {
        if (hwnd_) PostMessageW(hwnd_, kMsgMpvWakeup, 0, 0);
    })) {
        return false;
    }

    mpv_.set_volume(config_.volume);
    mpv_.set_speed(config_.speed);

    if (!overlay_.create(hInstance, hwnd_)) {
        return false;
    }

    taskbar_.init(hwnd_);
    smtc_.init(hwnd_, kMsgSmtcAction, kMsgSmtcSeek);

    wire_callbacks();
    ShowWindow(hwnd_, config_.maximized ? SW_SHOWMAXIMIZED : nCmdShow);
    UpdateWindow(hwnd_);
    overlay_.sync_bounds_to_owner();
    show_hud_temporarily();
    return true;
}

void MainWindow::wire_callbacks() {
    mpv_.on_state_changed = [this]() { sync_overlay_state(); };

    thumb_gen_.on_thumb_ready_bg = [this](ThumbFramePtr frame) {
        if (!frame) return;
        {
            std::lock_guard lock(thumb_mtx_);
            pending_thumb_ = std::move(frame);
        }
        if (hwnd_) {
            PostMessageW(hwnd_, kMsgThumbReady, 0, 0);
        }
    };

    overlay_.on_toggle_play = [this]() { mpv_.toggle_pause(); };
    overlay_.on_seek_fraction = [this](double frac, bool) { mpv_.seek_fraction(frac); };
    overlay_.on_request_thumbnail = [this](double seconds) {
        const double dur = mpv_.state().duration;
        if (dur <= 0.0) {
            overlay_.clear_preview_thumbnail();
            return;
        }
        const double clamped_sec = std::clamp(seconds, 0.0, dur);
        if (ThumbFramePtr cached = thumb_gen_.try_get_cached(clamped_sec)) {
            apply_thumbnail_frame(*cached, clamped_sec, false);
            return;
        }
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
        playlist_.clear();
        sync_overlay_state();
    };

    overlay_.on_user_activity = [this]() { show_hud_temporarily(); };
    overlay_.on_context_menu = [this](POINT pt) { show_context_menu(pt); };
}

int MainWindow::run_message_loop() {
    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}

void MainWindow::open_files(const std::vector<std::wstring>& paths, bool append) {
    if (paths.empty()) return;
    const media::Paths inputs(paths.begin(), paths.end());
    std::vector<std::wstring> files;
    for (const auto& file : media::expand(inputs)) files.push_back(file.wstring());
    if (files.empty()) {
        overlay_.show_osd(L"В папке нет доступных видео");
        return;
    }
    if (append && !playlist_.empty()) {
        playlist_.append_files(files);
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

    // Сброс pending_thumb_ строго ДО clear_preview_thumbnail() и set_media()
    {
        std::lock_guard lock(thumb_mtx_);
        pending_thumb_.reset();
    }
    overlay_.clear_preview_thumbnail();
    thumb_gen_.set_media(*cur, mpv_.state().duration);

    mpv_.load_file(*cur);
    const std::wstring title = fs::path(*cur).filename().wstring();
    SetWindowTextW(hwnd_, (title + L" — NoxPlayer").c_str());
    smtc_.update_metadata(title);
    sync_overlay_state();
}

void MainWindow::apply_thumbnail_frame(const ThumbFrame& frame, double seconds, bool redraw) {
    if (frame.width <= 0 || frame.height <= 0 || frame.bgra.empty()) return;
    overlay_.set_preview_thumbnail(
        seconds, frame.width, frame.height,
        frame.bgra.data(), frame.bgra.size(),
        redraw
    );
}

void MainWindow::handle_thumb_ready() {
    ThumbFramePtr frame;
    {
        std::lock_guard lock(thumb_mtx_);
        frame = std::move(pending_thumb_);
        pending_thumb_.reset();
    }
    if (!frame) return;

    const double sec = static_cast<double>(std::max<int64_t>(0, frame->bucket_sec));
    apply_thumbnail_frame(*frame, sec, true);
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
    os.playlist_titles = playlist_.titles();
    os.playlist_current_index = playlist_.empty() ? -1 : static_cast<int>(playlist_.current_index());
    overlay_.update_state(os);

    taskbar_.update(s.has_media, s.paused, s.time_pos, s.duration);
    smtc_.update_playback(s.has_media, s.paused, playlist_.has_prev(), playlist_.has_next());
    if (!s.media_title.empty()) {
        smtc_.update_metadata(s.media_title);
    }
    smtc_.update_timeline(s.time_pos, s.duration);
}

void MainWindow::show_hud_temporarily() {
    if (cursor_hidden_) {
        ShowCursor(TRUE);
        cursor_hidden_ = false;
    }
    if (!overlay_.is_hud_visible()) {
        overlay_.set_hud_visible(true);
    }
    KillTimer(hwnd_, kTimerHideHud);
    if (!overlay_.is_cursor_over_controls() && !overlay_.has_open_popup()) {
        SetTimer(hwnd_, kTimerHideHud, kHudHideMs, nullptr);
    }
}

void MainWindow::hide_hud_and_cursor() {
    KillTimer(hwnd_, kTimerHideHud);
    if (overlay_.is_cursor_over_controls() || overlay_.has_open_popup()) return;

    last_mouse_pos_ = {-1, -1};
    overlay_.set_hud_visible(false);
    if (!cursor_hidden_) {
        ShowCursor(FALSE);
        cursor_hidden_ = true;
    }
}

void MainWindow::toggle_fullscreen() {
    const DWORD style = static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_STYLE));
    if (!fullscreen_) {
        GetWindowPlacement(hwnd_, &prev_placement_);
        MONITORINFO mi{sizeof(mi)};
        if (GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY), &mi)) {
            SetWindowLongW(hwnd_, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW);
            SetWindowPos(hwnd_, HWND_TOP,
                         mi.rcMonitor.left, mi.rcMonitor.top,
                         mi.rcMonitor.right - mi.rcMonitor.left,
                         mi.rcMonitor.bottom - mi.rcMonitor.top,
                         SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
            fullscreen_ = true;
        }
    } else {
        SetWindowLongW(hwnd_, GWL_STYLE, style | WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU);
        SetWindowPlacement(hwnd_, &prev_placement_);
        SetWindowPos(hwnd_, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
        fullscreen_ = false;
    }
    overlay_.sync_bounds_to_owner();
    sync_overlay_state();
}

void MainWindow::handle_mouse_wheel(WPARAM wp) {
    const int delta = GET_WHEEL_DELTA_WPARAM(wp);
    if (delta == 0) return;

    if (GetKeyState(VK_CONTROL) & 0x8000) {
        const double step = (delta > 0) ? 0.1 : -0.1;
        mpv_.adjust_zoom(step);
        const int pct = static_cast<int>(std::llround(std::pow(2.0, std::clamp(mpv_.state().zoom + step, -1.0, 2.0)) * 100.0));
        overlay_.show_osd(std::format(L"Масштаб: {}%", pct));
    } else {
        const double step = (delta > 0) ? 5.0 : -5.0;
        mpv_.adjust_volume(step);
        const int vol = static_cast<int>(std::llround(std::clamp(mpv_.state().volume + step, 0.0, 150.0)));
        overlay_.show_osd(std::format(L"Громкость: {}%", vol));
    }
}

void MainWindow::show_context_menu(POINT screen_pt) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, kCmdOpenFile, L"Открыть файл…\tCtrl+O");
    AppendMenuW(menu, MF_STRING, kCmdAppendFiles, L"Добавить в плейлист…\tCtrl+Shift+O");
    AppendMenuW(menu, MF_STRING | (overlay_.is_playlist_open() ? MF_CHECKED : 0),
                kCmdTogglePlaylist, L"Боковая панель плейлиста (P)");

    HMENU zoom_menu = CreatePopupMenu();
    for (UINT i = 0; i < ARRAYSIZE(kZoomPresets); ++i) {
        const bool checked = std::abs(mpv_.state().zoom - kZoomPresets[i]) < 0.05;
        AppendMenuW(zoom_menu, MF_STRING | (checked ? MF_CHECKED : 0), kCmdZoomBase + i, kZoomLabels[i]);
    }
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(zoom_menu), L"Масштаб видео");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdOpenMpvLog, L"Открыть лог (mpv.log)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdExit, L"Выход");

    SetForegroundWindow(hwnd_);
    const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    screen_pt.x, screen_pt.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);

    if (cmd == kCmdOpenFile) {
        open_file_dialog(false);
    } else if (cmd == kCmdAppendFiles) {
        open_file_dialog(true);
    } else if (cmd == kCmdTogglePlaylist) {
        overlay_.toggle_playlist();
    } else if (cmd >= kCmdZoomBase && cmd < kCmdZoomBase + ARRAYSIZE(kZoomPresets)) {
        const double z = kZoomPresets[cmd - kCmdZoomBase];
        mpv_.set_zoom(z);
        overlay_.show_osd(std::wstring(L"Масштаб: ") + kZoomLabels[cmd - kCmdZoomBase]);
    } else if (cmd == kCmdOpenMpvLog) {
        open_mpv_log();
    } else if (cmd == kCmdExit) {
        PostMessageW(hwnd_, WM_CLOSE, 0, 0);
    }
}

void MainWindow::open_file_dialog(bool append_to_playlist) {
    std::vector<wchar_t> buf(32768, L'\0');
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = L"Видеофайлы\0*.mp4;*.mkv;*.avi;*.mov;*.webm;*.ts;*.m4v;*.mpg;*.mpeg;*.m2ts;*.wmv;*.flv;*.ogv;*.vob\0Все файлы\0*.*\0";
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = static_cast<DWORD>(buf.size());
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (GetOpenFileNameW(&ofn)) {
        const auto files = parse_multi_select_dialog_buffer(buf.data());
        open_files(files, append_to_playlist);
    }
}

void MainWindow::open_subtitle_dialog() {
    wchar_t buf[4096]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = L"Субтитры\0*.srt;*.ass;*.ssa;*.vtt;*.sub\0Все файлы\0*.*\0";
    ofn.lpstrFile = buf;
    ofn.nMaxFile = ARRAYSIZE(buf);
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    if (GetOpenFileNameW(&ofn)) {
        mpv_.add_external_sub(buf);
        overlay_.show_osd(L"Субтитры подключены");
    }
}

void MainWindow::open_mpv_log() {
    const fs::path log_path = fs::path(AppConfig::config_dir()) / L"mpv.log";
    std::error_code ec;
    fs::create_directories(log_path.parent_path(), ec);

    if (!fs::exists(log_path, ec)) {
        std::ofstream(log_path, std::ios::binary | std::ios::app).close();
    }

    const HINSTANCE res = ShellExecuteW(
        hwnd_, L"open", log_path.c_str(), nullptr,
        log_path.parent_path().c_str(), SW_SHOWNORMAL
    );
    if (reinterpret_cast<INT_PTR>(res) <= 32) {
        overlay_.show_osd(L"Не удалось открыть mpv.log");
    }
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
    if (self) return self->handle_message(msg, wp, lp);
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

        case kMsgThumbReady:
            handle_thumb_ready();
            return 0;

        case WM_TIMER:
            if (wp == kTimerHideHud) {
                hide_hud_and_cursor();
                return 0;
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
            mpv_.write_watch_later();
            capture_normal_window_rect();
            config_.save();
            {
                std::lock_guard lock(thumb_mtx_);
                pending_thumb_.reset();
            }
            overlay_.invalidate_visual_cache();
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
