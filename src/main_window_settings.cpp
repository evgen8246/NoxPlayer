#include "main_window.hpp"
#include "window_appearance.hpp"

#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <functional>

#include "playback_format.hpp"
#include "../resources/resource.h"

namespace {

struct SettingsDialogState {
    AppConfig config;
    bool picture_in_picture = false;
    std::function<void()> open_log;
};

void check_for_updates(HWND dialog) {
    std::wstring executable(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(), static_cast<DWORD>(executable.size()));
    if (!length || length >= executable.size()) {
        MessageBoxW(dialog, L"Не удалось определить папку плеера.", L"NoxPlayer", MB_OK | MB_ICONERROR);
        return;
    }
    executable.resize(length);
    const auto updater = std::filesystem::path(executable).parent_path() / L"update-player.ps1";
    if (GetFileAttributesW(updater.c_str()) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(dialog, L"Автообновление доступно для версии NoxPlayer, установленной через установщик.",
            L"NoxPlayer", MB_OK | MB_ICONINFORMATION);
        return;
    }

    wchar_t system_dir[MAX_PATH];
    const UINT system_length = GetSystemDirectoryW(system_dir, MAX_PATH);
    if (system_length && system_length < MAX_PATH) {
        const auto powershell = std::filesystem::path(system_dir) / L"WindowsPowerShell\\v1.0\\powershell.exe";
        const auto arguments = std::format(L"-NoProfile -ExecutionPolicy Bypass -File \"{}\"", updater.native());
        if (reinterpret_cast<INT_PTR>(ShellExecuteW(dialog, L"open", powershell.c_str(), arguments.c_str(),
                system_dir, SW_SHOWNORMAL)) > 32) return;
    }
    MessageBoxW(dialog, L"Не удалось запустить проверку обновлений.", L"NoxPlayer", MB_OK | MB_ICONERROR);
}

INT_PTR CALLBACK settings_dialog_proc(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (const auto styled = style_player_dialog(dialog, message, wp, lp)) return styled;
    if (message == WM_INITDIALOG) {
        auto* state = reinterpret_cast<SettingsDialogState*>(lp);
        SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(state));

        const HWND ram_combo = GetDlgItem(dialog, IDC_SETTINGS_RAM_CACHE);
        int selected_ram = static_cast<int>(std::size(kRamCachePresets)) - 1;
        const int cur_ram = ram_cache_preset(state->config.ram_cache_mb).total_mb;
        for (int i = 0; i < static_cast<int>(std::size(kRamCachePresets)); ++i) {
            SendMessageW(ram_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kRamCachePresets[i].label));
            if (kRamCachePresets[i].total_mb == cur_ram) selected_ram = i;
        }
        SendMessageW(ram_combo, CB_SETCURSEL, static_cast<WPARAM>(selected_ram), 0);

        const int vol = static_cast<int>(std::llround(clamp_volume(state->config.volume)));
        SetDlgItemTextW(dialog, IDC_SETTINGS_VOLUME, std::to_wstring(vol).c_str());

        const HWND speed_combo = GetDlgItem(dialog, IDC_SETTINGS_SPEED);
        int selected_speed = 2; // 1.0x
        const double cur_speed = clamp_playback_speed(state->config.speed);
        for (int i = 0; i < static_cast<int>(kSpeedPresets.size()); ++i) {
            const std::wstring label = format_speed_chip(kSpeedPresets[static_cast<size_t>(i)]);
            SendMessageW(speed_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
            if (std::abs(kSpeedPresets[static_cast<size_t>(i)] - cur_speed) < 0.01) selected_speed = i;
        }
        SendMessageW(speed_combo, CB_SETCURSEL, static_cast<WPARAM>(selected_speed), 0);

        CheckDlgButton(dialog, IDC_SETTINGS_DISK_CACHE,
            state->config.network_disk_cache ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dialog, IDC_SETTINGS_MAXIMIZED,
            state->config.maximized ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dialog, IDC_SETTINGS_ON_TOP,
            state->config.always_on_top ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dialog, IDC_SETTINGS_PIP, state->picture_in_picture ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dialog, IDC_SETTINGS_AUTO_NEXT,
            state->config.auto_next ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemTextW(dialog, IDC_SETTINGS_CONFIG_DIR, AppConfig::config_dir().c_str());
        SetDlgItemTextW(dialog, IDC_SETTINGS_VERSION, L"NoxPlayer " NOXPLAYER_VERSION);
        return TRUE;
    }

    if (message != WM_COMMAND) return FALSE;
    auto* state = reinterpret_cast<SettingsDialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (!state) return FALSE;

    switch (LOWORD(wp)) {
        case IDC_SETTINGS_CHECK_UPDATES:
            check_for_updates(dialog);
            return TRUE;

        case IDC_SETTINGS_OPEN_LOG:
            state->open_log();
            return TRUE;

        case IDOK: {
            const LRESULT ram_idx = SendDlgItemMessageW(dialog, IDC_SETTINGS_RAM_CACHE, CB_GETCURSEL, 0, 0);
            if (ram_idx >= 0 && ram_idx < static_cast<LRESULT>(std::size(kRamCachePresets))) {
                state->config.ram_cache_mb = kRamCachePresets[ram_idx].total_mb;
            }

            BOOL translated = FALSE;
            const UINT vol = GetDlgItemInt(dialog, IDC_SETTINGS_VOLUME, &translated, FALSE);
            if (translated) {
                state->config.volume = clamp_volume(vol);
            }

            const LRESULT speed_idx = SendDlgItemMessageW(dialog, IDC_SETTINGS_SPEED, CB_GETCURSEL, 0, 0);
            if (speed_idx >= 0 && speed_idx < static_cast<LRESULT>(kSpeedPresets.size())) {
                state->config.speed = kSpeedPresets[static_cast<size_t>(speed_idx)];
            }

            state->config.network_disk_cache = IsDlgButtonChecked(dialog, IDC_SETTINGS_DISK_CACHE) == BST_CHECKED;
            state->config.maximized = IsDlgButtonChecked(dialog, IDC_SETTINGS_MAXIMIZED) == BST_CHECKED;
            state->config.always_on_top = IsDlgButtonChecked(dialog, IDC_SETTINGS_ON_TOP) == BST_CHECKED;
            state->picture_in_picture = IsDlgButtonChecked(dialog, IDC_SETTINGS_PIP) == BST_CHECKED;
            state->config.auto_next = IsDlgButtonChecked(dialog, IDC_SETTINGS_AUTO_NEXT) == BST_CHECKED;
            EndDialog(dialog, IDOK);
            return TRUE;
        }

        case IDCANCEL:
            EndDialog(dialog, IDCANCEL);
            return TRUE;

        default:
            return FALSE;
    }
}

} // namespace

void MainWindow::open_settings_dialog() {
    if (modal_dialog_open_) return;
    SettingsDialogState state{};
    state.config = config_;
    state.picture_in_picture = picture_in_picture_;
    state.open_log = [this] { open_mpv_log(); };
    if (initialized_) {
        state.config.volume = mpv_.state().volume;
        state.config.speed = clamp_playback_speed(mpv_.state().speed);
    }

    const auto result = run_player_dialog([&] {
        return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SETTINGS), hwnd_,
            settings_dialog_proc, reinterpret_cast<LPARAM>(&state));
    });
    if (result == -1) {
        overlay_.show_osd(L"Не удалось открыть окно настроек");
        return;
    }
    if (result != IDOK) return;

    config_ = state.config;
    apply_playback_settings();
    set_always_on_top(config_.always_on_top, false);
    set_picture_in_picture(state.picture_in_picture, false);
    config_.save();
    overlay_.show_osd(std::format(L"Настройки сохранены (ОЗУ кэш: {} МБ)", config_.ram_cache_mb));
}
