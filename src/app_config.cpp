#include "app_config.hpp"

#include <windows.h>
#include <shlobj.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "win_util.hpp"

namespace fs = std::filesystem;

AppConfig::AppConfig() {
    win_x = CW_USEDEFAULT;
    win_y = CW_USEDEFAULT;
}

static std::wstring resolve_config_dir() {
    const DWORD capacity = GetEnvironmentVariableW(L"NOXPLAYER_CONFIG_DIR", nullptr, 0);
    if (capacity > 1) {
        std::wstring configured(capacity, L'\0');
        const DWORD length = GetEnvironmentVariableW(L"NOXPLAYER_CONFIG_DIR", configured.data(), capacity);
        if (length > 0 && length < capacity) {
            configured.resize(length);
            const fs::path path(configured);
            if (path.is_absolute()) {
                std::error_code ec;
                fs::create_directories(path, ec);
                if (!ec) return configured;
            }
        }
    }

    PWSTR raw = nullptr;
    std::wstring base;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &raw)) && raw) {
        base = raw;
        CoTaskMemFree(raw);
    } else {
        base = L".";
    }
    const fs::path dir = fs::path(base) / L"MiniPlayer";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir.wstring();
}

std::wstring AppConfig::config_dir() {
    static const std::wstring directory = resolve_config_dir();
    return directory;
}

std::wstring AppConfig::config_file_path() {
    return (fs::path(config_dir()) / L"player.ini").wstring();
}

std::wstring AppConfig::watch_later_dir() {
    const fs::path dir = fs::path(config_dir()) / L"watch_later";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir.wstring();
}

void AppConfig::load() {
    std::ifstream in{fs::path(config_file_path())};
    read(in);
}

bool AppConfig::save() const {
    std::ostringstream text;
    write(text);
    return write_file_atomically(config_file_path(), text.str());
}
