#include "update_helper.hpp"

#include <filesystem>
#include <format>

#include "app_config.hpp"
#include "win_util.hpp"

namespace update_helper {
std::filesystem::path update_result_path() {
    return std::filesystem::path(AppConfig::config_dir()) / L"update-result.ini";
}

// Setup can close the player before the helper knows the outcome.
std::optional<Result> take_result() {
    const auto path = update_result_path();
    wchar_t text[256]{};
    for (const auto key : {L"Info", L"Error"}) {
        if (GetPrivateProfileStringW(L"Update", key, L"", text, 256, path.c_str())) {
            DeleteFileW(path.c_str());
            return Result{text, lstrcmpW(key, L"Error") == 0};
        }
    }
    return std::nullopt;
}

Launch start(HWND dialog) {
    const auto executable = current_exe_path();
    if (executable.empty()) {
        return {nullptr, L"Не удалось определить папку плеера.", true};
    }
    const auto updater = std::filesystem::path(executable).parent_path() / L"update-player.ps1";
    if (GetFileAttributesW(updater.c_str()) == INVALID_FILE_ATTRIBUTES) {
        return {nullptr, L"Для портативной версии скачайте обновление вручную.", false};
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
            return {process.hProcess, nullptr, false};
        }
    }
    return {nullptr, L"Не удалось запустить проверку обновлений.", true};
}
}
