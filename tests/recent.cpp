#ifdef NDEBUG
#undef NDEBUG
#endif

#include "recent.hpp"
#include "app_config.hpp"

#include <cassert>
#include <filesystem>
#include <format>
#include <windows.h>

namespace fs = std::filesystem;

int main() {
    const auto dir = fs::temp_directory_path() /
        std::format(L"nox-recent-{}-{}", GetCurrentProcessId(), GetTickCount64());
    assert(SetEnvironmentVariableW(L"NOXPLAYER_CONFIG_DIR", dir.c_str()));
    const auto first_path = (dir / L"first.mkv").wstring();
    const auto second_path = (dir / L"second.mkv").wstring();
    RecentVideos first, second;
    first.load();
    second.load();

    first.remember(first_path, 20, 60);
    second.remember(second_path, 30, 60);
    RecentVideos saved;
    saved.load();
    assert(saved.items().size() == 2);
    assert(saved.items()[0].path == second_path);
    assert(saved.items()[1].path == first_path);

    first.remember(first_path, 60, 60);
    saved.load();
    assert(saved.items().size() == 1);
    assert(saved.items()[0].path == second_path);
    const auto history_file = dir / L"recent.txt";
    HANDLE history_lock = CreateFileW(history_file.c_str(), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(history_lock != INVALID_HANDLE_VALUE);
    assert(!first.remember(first_path, 15, 60));
    assert(first.items().size() == 1);
    CloseHandle(history_lock);
    assert(first.remember(first_path, 15, 60));
    saved.load();
    assert(saved.items().size() == 2);

    AppConfig config;
    assert(config.save());
    HANDLE config_lock = CreateFileW(AppConfig::config_file_path().c_str(), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    assert(config_lock != INVALID_HANDLE_VALUE);
    assert(!config.save());
    CloseHandle(config_lock);
    assert(config.save());
    fs::remove_all(dir);
}
