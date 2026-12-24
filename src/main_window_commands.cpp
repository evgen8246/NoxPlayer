#include "main_window.hpp"

#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>

#include "media_inputs.hpp"
#include "playback_format.hpp"

namespace fs = std::filesystem;

namespace {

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

// Pairs of a label and its patterns, each ending with a null character.
std::wstring video_file_filter() {
    using namespace std::string_literals;
    std::wstring filter = L"Видеофайлы\0"s;
    for (const auto extension : media::video_extensions) {
        filter += L'*';
        filter.append(extension.begin(), extension.end());
        filter += L';';
    }
    filter.back() = L'\0';
    return filter + L"Все файлы\0*.*\0"s;
}

} // namespace

bool MainWindow::handle_key_down(WPARAM key, LPARAM flags) {
    const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    switch (key) {
        case 'O':
            if (!ctrl) return false;
            if (!(flags & (1LL << 30))) open_file_dialog((GetKeyState(VK_SHIFT) & 0x8000) != 0);
            break;
        case VK_SPACE: mpv_.toggle_pause(); break;
        case VK_LEFT:
        case VK_RIGHT: {
            const int direction = key == VK_LEFT ? -1 : 1;
            if (ctrl) {
                mpv_.step_chapter(direction);
                overlay_.show_osd(direction < 0 ? L"Предыдущая глава" : L"Следующая глава");
            } else {
                const double step = 5.0 * direction;
                mpv_.seek_relative(step);
                const auto& state = mpv_.state();
                overlay_.show_osd(format_seek_osd(step, state.time_pos, state.duration));
            }
            break;
        }
        case VK_PRIOR: handle_smtc_action(SmtcAction::Previous); break;
        case VK_NEXT: handle_smtc_action(SmtcAction::Next); break;
        case 'P': overlay_.toggle_playlist(); break;
        case 'F':
        case VK_F11: toggle_fullscreen(); break;
        case 'T':
            if (!ctrl) toggle_always_on_top();
            break;
        case 'M': mpv_.toggle_mute(); break;
        case 'I': if (!ctrl) set_picture_in_picture(!picture_in_picture_); break;
        case VK_ESCAPE:
            if (overlay_.is_playlist_open()) overlay_.set_playlist_open(false);
            else if (fullscreen_) toggle_fullscreen();
            else if (picture_in_picture_) set_picture_in_picture(false);
            break;
        default: return false;
    }
    return true;
}

void MainWindow::handle_mouse_wheel(WPARAM wp) {
    const int delta = GET_WHEEL_DELTA_WPARAM(wp);
    if (delta == 0) return;

    if (GetKeyState(VK_CONTROL) & 0x8000) {
        const double step = (delta > 0) ? 0.1 : -0.1;
        mpv_.adjust_zoom(step);
        const int pct = static_cast<int>(std::llround(std::pow(2.0, clamp_zoom(mpv_.state().zoom + step)) * 100.0));
        overlay_.show_osd(std::format(L"Масштаб: {}%", pct));
    } else {
        const double step = (delta > 0) ? 5.0 : -5.0;
        mpv_.adjust_volume(step);
        const int vol = static_cast<int>(std::llround(clamp_volume(mpv_.state().volume + step)));
        overlay_.show_osd(std::format(L"Громкость: {}%", vol));
    }
}

void MainWindow::show_context_menu(POINT screen_pt) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;

    AppendMenuW(menu, MF_STRING, kCmdOpenFile, L"Открыть файл…\tCtrl+O");
    AppendMenuW(menu, MF_STRING, kCmdOpenUrl, L"Открыть URL…");
    AppendMenuW(menu, MF_STRING, kCmdAppendFiles, L"Добавить в плейлист…\tCtrl+Shift+O");
    AppendMenuW(menu, MF_STRING | (overlay_.is_playlist_open() ? MF_CHECKED : 0),
                kCmdTogglePlaylist, L"Боковая панель плейлиста (P)");
    AppendMenuW(menu, MF_STRING | (config_.always_on_top ? MF_CHECKED : 0),
                kCmdAlwaysOnTop, L"Мини-окно при переключении\tT");
    AppendMenuW(menu, MF_STRING | (picture_in_picture_ ? MF_CHECKED : 0),
                kCmdPictureInPicture, L"Окно в окне\tI");

    HMENU zoom_menu = CreatePopupMenu();
    for (UINT i = 0; i < ARRAYSIZE(kZoomPresets); ++i) {
        const bool checked = std::abs(mpv_.state().zoom - kZoomPresets[i]) < 0.05;
        AppendMenuW(zoom_menu, MF_STRING | (checked ? MF_CHECKED : 0), kCmdZoomBase + i, kZoomLabels[i]);
    }
    AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(zoom_menu), L"Масштаб видео");

    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdSettings, L"Настройки…");
    AppendMenuW(menu, MF_STRING, kCmdOpenMpvLog, L"Открыть лог (mpv.log)");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kCmdExit, L"Выход");

    SetForegroundWindow(hwnd_);
    const UINT cmd = run_modal([&] {
        return TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                              screen_pt.x, screen_pt.y, 0, hwnd_, nullptr);
    });
    DestroyMenu(menu);

    run_menu_command(cmd);
}

void MainWindow::run_menu_command(UINT cmd) {
    if (cmd >= kCmdZoomBase && cmd < kCmdZoomBase + ARRAYSIZE(kZoomPresets)) {
        const UINT preset = cmd - kCmdZoomBase;
        mpv_.set_zoom(kZoomPresets[preset]);
        overlay_.show_osd(std::wstring(L"Масштаб: ") + kZoomLabels[preset]);
        return;
    }
    switch (cmd) {
        case kCmdOpenFile:         open_file_dialog(false); break;
        case kCmdAppendFiles:      open_file_dialog(true); break;
        case kCmdOpenUrl:          open_url_dialog(); break;
        case kCmdTogglePlaylist:   overlay_.toggle_playlist(); break;
        case kCmdPictureInPicture: set_picture_in_picture(!picture_in_picture_); break;
        case kCmdAlwaysOnTop:      toggle_always_on_top(); break;
        case kCmdSettings:         open_settings_dialog(); break;
        case kCmdOpenMpvLog:       open_mpv_log(); break;
        case kCmdExit:             PostMessageW(hwnd_, WM_CLOSE, 0, 0); break;
        default:                   break;  // Menu dismissed.
    }
}

void MainWindow::open_file_dialog(bool append_to_playlist) {
    std::vector<wchar_t> buf(32768, L'\0');
    const std::wstring filter = video_file_filter();
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd_;
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = buf.data();
    ofn.nMaxFile = static_cast<DWORD>(buf.size());
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_EXPLORER;
    if (run_modal([&] { return GetOpenFileNameW(&ofn); })) {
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
    if (run_modal([&] { return GetOpenFileNameW(&ofn); })) {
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
