#include "app_config.hpp"

#include <shlobj.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <cmath>
#include <stdexcept>

#include "win_util.hpp"

namespace fs = std::filesystem;

int AppConfig::normalize_ram_cache_mb(int mb) {
    if (mb <= 64) return 64;
    if (mb <= 256) return 256;
    if (mb <= 512) return 512;
    return 1024;
}

std::wstring AppConfig::config_dir() {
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
    if (!in.is_open()) return;

    std::string line;
    while (std::getline(in, line)) {
        const size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = line.substr(0, eq);
        const std::string val = line.substr(eq + 1);
        try {
            if (key == "win_x") win_x = std::stoi(val);
            else if (key == "win_y") win_y = std::stoi(val);
            else if (key == "win_w") win_w = std::clamp(std::stoi(val), 480, 7680);
            else if (key == "win_h") win_h = std::clamp(std::stoi(val), 320, 4320);
            else if (key == "maximized") maximized = (val == "1" || val == "true");
            else if (key == "always_on_top") always_on_top = (val == "1" || val == "true");
            else if (key == "auto_next") auto_next = (val == "1" || val == "true");
            else if (key == "network_disk_cache") network_disk_cache = (val == "1" || val == "true");
            else if (key == "ram_cache_mb") ram_cache_mb = normalize_ram_cache_mb(std::stoi(val));
            else if (key == "volume") {
                const double parsed = std::stod(val);
                if (std::isfinite(parsed)) volume = std::clamp(parsed, 0.0, 150.0);
            }
            else if (key == "speed") speed = clamp_playback_speed(std::stod(val));
        } catch (const std::invalid_argument&) {
        } catch (const std::out_of_range&) {
        }
    }
}

void AppConfig::save() const {
    const fs::path path(config_file_path());
    const fs::path temp = path.parent_path() / std::format(
        L"player.{}.{}.tmp", GetCurrentProcessId(), GetTickCount64());
    std::ofstream out(temp, std::ios::trunc);
    if (!out.is_open()) return;

    out << std::format("win_x={}\n", win_x);
    out << std::format("win_y={}\n", win_y);
    out << std::format("win_w={}\n", win_w);
    out << std::format("win_h={}\n", win_h);
    out << std::format("maximized={}\n", maximized ? 1 : 0);
    out << std::format("always_on_top={}\n", always_on_top ? 1 : 0);
    out << std::format("auto_next={}\n", auto_next ? 1 : 0);
    out << std::format("network_disk_cache={}\n", network_disk_cache ? 1 : 0);
    out << std::format("ram_cache_mb={}\n", normalize_ram_cache_mb(ram_cache_mb));
    out << std::format("volume={:.1f}\n", volume);
    out << std::format("speed={:.2f}\n", clamp_playback_speed(speed));
    out.close();
    if (!out || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::error_code ec;
        fs::remove(temp, ec);
    }
}
