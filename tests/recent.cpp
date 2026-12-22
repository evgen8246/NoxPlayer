#ifdef NDEBUG
#undef NDEBUG
#endif

#include "recent.hpp"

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
    fs::remove_all(dir);
}
