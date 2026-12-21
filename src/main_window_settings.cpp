#include "main_window.hpp"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <format>

#include "win_util.hpp"
#include "../resources/resource.h"

namespace {

struct RamCachePreset {
    int total_mb;
    const wchar_t* label;
};

constexpr RamCachePreset kRamCachePresets[] = {
    {64,   L"64 МБ (слабые ПК, ~2 мин)"},
    {256,  L"256 МБ (экономный, ~5 мин)"},
    {512,  L"512 МБ (сбалансированный, ~10 мин)"},
    {1024, L"1 ГБ (максимальный, 10 мин HLS)"},
};

struct SettingsDialogState {
    AppConfig config;
    bool open_log_requested = false;
};

INT_PTR CALLBACK settings_dialog_proc(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_INITDIALOG) {
        auto* state = reinterpret_cast<SettingsDialogState*>(lp);
        SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(state));

        const HWND ram_combo = GetDlgItem(dialog, IDC_SETTINGS_RAM_CACHE);
        int selected_ram = static_cast<int>(std::size(kRamCachePresets)) - 1;
        const int cur_ram = AppConfig::normalize_ram_cache_mb(state->config.ram_cache_mb);
        for (int i = 0; i < static_cast<int>(std::size(kRamCachePresets)); ++i) {
            SendMessageW(ram_combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kRamCachePresets[i].label));
            if (kRamCachePresets[i].total_mb == cur_ram) selected_ram = i;
        }
        SendMessageW(ram_combo, CB_SETCURSEL, static_cast<WPARAM>(selected_ram), 0);

        const int vol = static_cast<int>(std::llround(std::clamp(state->config.volume, 0.0, 150.0)));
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
        CheckDlgButton(dialog, IDC_SETTINGS_AUTO_NEXT,
            state->config.auto_next ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemTextW(dialog, IDC_SETTINGS_CONFIG_DIR, AppConfig::config_dir().c_str());
        return TRUE;
    }

    if (message != WM_COMMAND) return FALSE;
    auto* state = reinterpret_cast<SettingsDialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (!state) return FALSE;

    switch (LOWORD(wp)) {
        case IDC_SETTINGS_OPEN_LOG:
            state->open_log_requested = true;
            return TRUE;

        case IDOK: {
            const LRESULT ram_idx = SendDlgItemMessageW(dialog, IDC_SETTINGS_RAM_CACHE, CB_GETCURSEL, 0, 0);
            if (ram_idx >= 0 && ram_idx < static_cast<LRESULT>(std::size(kRamCachePresets))) {
                state->config.ram_cache_mb = kRamCachePresets[ram_idx].total_mb;
            }

            BOOL translated = FALSE;
            const UINT vol = GetDlgItemInt(dialog, IDC_SETTINGS_VOLUME, &translated, FALSE);
            if (translated) {
                state->config.volume = static_cast<double>(std::clamp<UINT>(vol, 0, 150));
            }

            const LRESULT speed_idx = SendDlgItemMessageW(dialog, IDC_SETTINGS_SPEED, CB_GETCURSEL, 0, 0);
            if (speed_idx >= 0 && speed_idx < static_cast<LRESULT>(kSpeedPresets.size())) {
                state->config.speed = kSpeedPresets[static_cast<size_t>(speed_idx)];
            }

            state->config.network_disk_cache = IsDlgButtonChecked(dialog, IDC_SETTINGS_DISK_CACHE) == BST_CHECKED;
            state->config.maximized = IsDlgButtonChecked(dialog, IDC_SETTINGS_MAXIMIZED) == BST_CHECKED;
            state->config.always_on_top = IsDlgButtonChecked(dialog, IDC_SETTINGS_ON_TOP) == BST_CHECKED;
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
    SettingsDialogState state{};
    state.config = config_;
    state.config.volume = mpv_.state().volume;
    state.config.speed = clamp_playback_speed(mpv_.state().speed);

    modal_dialog_open_ = true;
    KillTimer(hwnd_, kTimerHideHud);
    ensure_cursor_visible();

    const HINSTANCE instance = GetModuleHandleW(nullptr);
    const auto result = DialogBoxParamW(instance, MAKEINTRESOURCEW(IDD_SETTINGS), hwnd_,
        settings_dialog_proc, reinterpret_cast<LPARAM>(&state));

    modal_dialog_open_ = false;
    show_hud_temporarily();
    if (result == -1) {
        overlay_.show_osd(L"Не удалось открыть окно настроек");
        return;
    }
    if (state.open_log_requested) {
        open_mpv_log();
    }
    if (result != IDOK) return;

    config_.ram_cache_mb = AppConfig::normalize_ram_cache_mb(state.config.ram_cache_mb);
    config_.network_disk_cache = state.config.network_disk_cache;
    config_.maximized = state.config.maximized;
    config_.always_on_top = state.config.always_on_top;
    config_.auto_next = state.config.auto_next;
    config_.volume = std::clamp(state.config.volume, 0.0, 150.0);
    config_.speed = clamp_playback_speed(state.config.speed);

    mpv_.set_ram_cache_mb(config_.ram_cache_mb);
    mpv_.set_volume(config_.volume);
    mpv_.set_speed(config_.speed);
    set_always_on_top(config_.always_on_top, false);
    config_.save();
    overlay_.show_osd(std::format(L"Настройки сохранены (ОЗУ кэш: {} МБ)", config_.ram_cache_mb));
}
