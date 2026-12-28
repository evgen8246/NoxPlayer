#include "main_window.hpp"
#include "window_appearance.hpp"

#include <windows.h>
#include <commctrl.h>

#include <filesystem>
#include <format>
#include <functional>

#include "playback_format.hpp"
#include "win_util.hpp"
#include "../resources/resource.h"

namespace {

// Keep these values in sync with UpdatePaths.Notice in update-player.ps1.
enum class UpdateNotice : ULONG_PTR { Info = 1, Error, Offer, Busy };
enum class UpdatePhase { Checking, Offered, Approved, Applying, Finished };

struct SettingsDialogState {
    AppConfig config;
    HANDLE updater = nullptr;
    UpdatePhase update = UpdatePhase::Finished;
    bool picture_in_picture = false;
    std::function<void()> open_log;
};

constexpr UINT kUpdateProgress = WM_APP + 42;
constexpr UINT_PTR kUpdateTimer = 1;

void update_text(HWND dialog, const wchar_t* text, bool error = false) {
    const HWND label = GetDlgItem(dialog, IDC_UPDATE_STATUS);
    SetWindowLongPtrW(label, GWLP_USERDATA, error);
    SetWindowTextW(label, text);
}

std::filesystem::path update_result_path() {
    return std::filesystem::path(AppConfig::config_dir()) / L"update-result.ini";
}

// Setup can close the player before the helper knows the outcome.
void show_update_result(HWND dialog) {
    const auto path = update_result_path();
    wchar_t text[256]{};
    for (const auto key : {L"Info", L"Error"}) {
        if (GetPrivateProfileStringW(L"Update", key, L"", text, 256, path.c_str())) {
            update_text(dialog, text, lstrcmpW(key, L"Error") == 0);
            DeleteFileW(path.c_str());
            break;
        }
    }
}

void show_update_choice(HWND dialog, bool offer) {
    ShowWindow(GetDlgItem(dialog, IDC_SETTINGS_CHECK_UPDATES), offer ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(dialog, IDC_UPDATE_INSTALL), offer ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(dialog, IDC_UPDATE_LATER), offer ? SW_SHOW : SW_HIDE);
}

void update_progress(HWND dialog, int percent) {
    const HWND bar = GetDlgItem(dialog, IDC_UPDATE_PROGRESS);
    const auto style = GetWindowLongPtrW(bar, GWL_STYLE);
    const bool checking = percent < 0;
    SetWindowLongPtrW(bar, GWL_STYLE, checking ? style | PBS_MARQUEE : style & ~PBS_MARQUEE);
    SendMessageW(bar, PBM_SETMARQUEE, checking, 30);
    if (!checking) SendMessageW(bar, PBM_SETPOS, percent, 0);
    ShowWindow(bar, SW_SHOW);
}

void check_for_updates(HWND dialog, SettingsDialogState& state) {
    const auto executable = current_exe_path();
    if (executable.empty()) {
        update_text(dialog, L"Не удалось определить папку плеера.", true);
        return;
    }
    const auto updater = std::filesystem::path(executable).parent_path() / L"update-player.ps1";
    if (GetFileAttributesW(updater.c_str()) == INVALID_FILE_ATTRIBUTES) {
        update_text(dialog, L"Для портативной версии скачайте обновление вручную.");
        return;
    }

    wchar_t system_dir[MAX_PATH];
    const UINT system_length = GetSystemDirectoryW(system_dir, MAX_PATH);
    if (system_length && system_length < MAX_PATH) {
        const auto powershell = std::filesystem::path(system_dir) / L"WindowsPowerShell\\v1.0\\powershell.exe";
        auto command = std::format(L"\"{}\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"{}\" "
                                   L"-Dialog {} -ResultPath \"{}\"", powershell.native(), updater.native(),
                                   reinterpret_cast<INT_PTR>(dialog), update_result_path().native());
        STARTUPINFOW startup{sizeof(STARTUPINFOW)};
        PROCESS_INFORMATION process{};
        if (CreateProcessW(powershell.c_str(), command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                           nullptr, system_dir, &startup, &process)) {
            CloseHandle(process.hThread);
            state.updater = process.hProcess;
            state.update = UpdatePhase::Checking;
            EnableWindow(GetDlgItem(dialog, IDC_SETTINGS_CHECK_UPDATES), FALSE);
            update_text(dialog, L"Проверяем обновления…");
            update_progress(dialog, -1);
            SetTimer(dialog, kUpdateTimer, 150, nullptr);
            return;
        }
    }
    update_text(dialog, L"Не удалось запустить проверку обновлений.", true);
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

        CheckDlgButton(dialog, IDC_SETTINGS_ON_TOP,
            state->config.always_on_top ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dialog, IDC_SETTINGS_PIP, state->picture_in_picture ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(dialog, IDC_SETTINGS_AUTO_NEXT,
            state->config.auto_next ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemTextW(dialog, IDC_SETTINGS_CONFIG_DIR, AppConfig::config_dir().c_str());
        SetDlgItemTextW(dialog, IDC_SETTINGS_VERSION, L"NoxPlayer " NOXPLAYER_VERSION);
        show_update_result(dialog);
        return TRUE;
    }

    auto* state = reinterpret_cast<SettingsDialogState*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (!state) return FALSE;

    if (message == WM_COPYDATA && state->updater && wp == GetProcessId(state->updater) && lp) {
        const auto& data = *reinterpret_cast<const COPYDATASTRUCT*>(lp);
        if (!data.lpData || data.cbData == 0 || data.cbData > 510 || data.cbData % sizeof(wchar_t)) return FALSE;
        const auto notice = static_cast<UpdateNotice>(data.dwData);
        const std::wstring text(static_cast<const wchar_t*>(data.lpData), data.cbData / sizeof(wchar_t));
        if (notice == UpdateNotice::Offer) {
            // The helper waits outside the UI thread. Only an explicit click approves installation.
            if (state->update == UpdatePhase::Checking) {
                state->update = UpdatePhase::Offered;
                ShowWindow(GetDlgItem(dialog, IDC_UPDATE_PROGRESS), SW_HIDE);
                update_text(dialog, text.c_str());
                show_update_choice(dialog, true);
            }
            const int reply = state->update == UpdatePhase::Offered ? 2 :
                              state->update == UpdatePhase::Approved ? 1 : 0;
            SetWindowLongPtrW(dialog, DWLP_MSGRESULT, reply);
            return TRUE;
        }
        if (notice == UpdateNotice::Busy) {
            state->update = UpdatePhase::Applying;
            update_progress(dialog, -1);
        } else if (notice == UpdateNotice::Info || notice == UpdateNotice::Error) {
            state->update = UpdatePhase::Finished;
            ShowWindow(GetDlgItem(dialog, IDC_UPDATE_PROGRESS), SW_HIDE);
        } else {
            return FALSE;
        }
        update_text(dialog, text.c_str(), notice == UpdateNotice::Error);
        SetWindowLongPtrW(dialog, DWLP_MSGRESULT, 1);
        return TRUE;
    }
    if (message == kUpdateProgress && state->updater && wp == GetProcessId(state->updater) &&
        state->update == UpdatePhase::Approved && lp >= 0 && lp <= 100) {
        update_progress(dialog, static_cast<int>(lp));
        update_text(dialog, std::format(L"Загрузка обновления… {} %", lp).c_str());
        return TRUE;
    }
    if (message == WM_TIMER && wp == kUpdateTimer && state->updater) {
        if (WaitForSingleObject(state->updater, 0) == WAIT_OBJECT_0) {
            KillTimer(dialog, kUpdateTimer);
            CloseHandle(state->updater);
            state->updater = nullptr;
            if (state->update != UpdatePhase::Finished) {
                update_text(dialog, L"Обновление прервано. Повторите проверку.", true);
                state->update = UpdatePhase::Finished;
            }
            show_update_choice(dialog, false);
            ShowWindow(GetDlgItem(dialog, IDC_UPDATE_PROGRESS), SW_HIDE);
            EnableWindow(GetDlgItem(dialog, IDC_SETTINGS_CHECK_UPDATES), TRUE);
        }
        return TRUE;
    }
    if (message != WM_COMMAND) return FALSE;
    switch (LOWORD(wp)) {
        case IDC_SETTINGS_CHECK_UPDATES:
            if (!state->updater) check_for_updates(dialog, *state);
            return TRUE;

        case IDC_UPDATE_INSTALL:
        case IDC_UPDATE_LATER: {
            if (!state->updater || state->update != UpdatePhase::Offered) return TRUE;
            const bool install = LOWORD(wp) == IDC_UPDATE_INSTALL;
            state->update = install ? UpdatePhase::Approved : UpdatePhase::Finished;
            show_update_choice(dialog, false);
            update_text(dialog, install ? L"Загрузка обновления…" : L"Обновление отложено.");
            if (install) update_progress(dialog, 0);
            return TRUE;
        }

        case IDC_SETTINGS_OPEN_LOG:
            state->open_log();
            return TRUE;

        case IDOK: {
            const LRESULT ram_idx = SendDlgItemMessageW(dialog, IDC_SETTINGS_RAM_CACHE, CB_GETCURSEL, 0, 0);
            if (ram_idx >= 0 && ram_idx < static_cast<LRESULT>(std::size(kRamCachePresets))) {
                state->config.ram_cache_mb = kRamCachePresets[ram_idx].total_mb;
            }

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
    INITCOMMONCONTROLSEX controls{sizeof(INITCOMMONCONTROLSEX), ICC_PROGRESS_CLASS};
    InitCommonControlsEx(&controls);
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
    if (state.updater) CloseHandle(state.updater);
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
