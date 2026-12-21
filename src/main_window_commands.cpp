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

} // namespace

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

    modal_dialog_open_ = true;
    KillTimer(hwnd_, kTimerHideHud);
    ensure_cursor_visible();

    AppendMenuW(menu, MF_STRING, kCmdOpenFile, L"Открыть файл…\tCtrl+O");
    AppendMenuW(menu, MF_STRING, kCmdOpenUrl, L"Открыть URL…");
    AppendMenuW(menu, MF_STRING, kCmdAppendFiles, L"Добавить в плейлист…\tCtrl+Shift+O");
    AppendMenuW(menu, MF_STRING | (overlay_.is_playlist_open() ? MF_CHECKED : 0),
                kCmdTogglePlaylist, L"Боковая панель плейлиста (P)");
    AppendMenuW(menu, MF_STRING | (config_.always_on_top ? MF_CHECKED : 0),
                kCmdAlwaysOnTop, L"Поверх всех окон\tT");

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
    const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    screen_pt.x, screen_pt.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    modal_dialog_open_ = false;
    show_hud_temporarily();

    if (cmd == kCmdOpenFile) {
        open_file_dialog(false);
    } else if (cmd == kCmdOpenUrl) {
        open_url_dialog();
    } else if (cmd == kCmdAppendFiles) {
        open_file_dialog(true);
    } else if (cmd == kCmdTogglePlaylist) {
        overlay_.toggle_playlist();
    } else if (cmd == kCmdAlwaysOnTop) {
        toggle_always_on_top();
    } else if (cmd >= kCmdZoomBase && cmd < kCmdZoomBase + ARRAYSIZE(kZoomPresets)) {
        const double z = kZoomPresets[cmd - kCmdZoomBase];
        mpv_.set_zoom(z);
        overlay_.show_osd(std::wstring(L"Масштаб: ") + kZoomLabels[cmd - kCmdZoomBase]);
    } else if (cmd == kCmdSettings) {
        open_settings_dialog();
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
