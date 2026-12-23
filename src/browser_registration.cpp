#include "browser_registration.hpp"

#include <windows.h>

#include <filesystem>
#include <fstream>
#include <string>

#include "app_config.hpp"
#include "json_text.hpp"
#include "win_util.hpp"

namespace fs = std::filesystem;

namespace {

constexpr wchar_t kNativeHostName[] = L"com.miniplayer.bridge";

bool set_hkcu_default_string(const wchar_t* subkey, const std::wstring& value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, subkey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return false;
    }
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    const LONG rc = RegSetValueExW(key, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(key);
    return rc == ERROR_SUCCESS;
}

} // namespace

bool register_browser_host(std::wstring_view extension_id) {
    if (extension_id.empty()) return false;

    const std::wstring exe = current_exe_path();
    if (exe.empty()) return false;

    const fs::path app_dir(AppConfig::config_dir());
    const fs::path manifest_path = app_dir / L"native_host.json";
    const fs::path bat_path = app_dir / L"native_host.bat";

    // Chrome/Edge Native Messaging запускает файл без аргументов, поэтому создаём мини-обёртку .bat
    {
        std::ofstream bat(bat_path, std::ios::binary | std::ios::trunc);
        if (!bat.is_open()) return false;
        bat << "@echo off\r\n"
            << "chcp 65001 >nul\r\n"
            << "\"" << utf16_to_utf8(exe) << "\" --native-host\r\n";
    }

    {
        std::ofstream mf(manifest_path, std::ios::binary | std::ios::trunc);
        if (!mf.is_open()) return false;
        mf << "{\n"
           << "  \"name\": \"" << utf16_to_utf8(kNativeHostName) << "\",\n"
           << "  \"description\": \"NoxPlayer Native Messaging Bridge\",\n"
           << "  \"path\": \"" << json_text::escape(utf16_to_utf8(bat_path.wstring())) << "\",\n"
           << "  \"type\": \"stdio\",\n"
           << "  \"allowed_origins\": [\n"
           << "    \"chrome-extension://" << json_text::escape(utf16_to_utf8(extension_id)) << "/\"\n"
           << "  ]\n"
           << "}\n";
    }

    const std::wstring manifest = manifest_path.wstring();
    bool registered = false;
    for (const wchar_t* browser : {L"Google\\Chrome", L"Microsoft\\Edge"}) {
        const std::wstring key = std::wstring(L"Software\\") + browser +
            L"\\NativeMessagingHosts\\" + kNativeHostName;
        registered |= set_hkcu_default_string(key.c_str(), manifest);
    }
    return registered;
}
