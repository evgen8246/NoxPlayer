#include "recent.hpp"
#include "playback_events.hpp"
#include "app_config.hpp"
#include "win_util.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <windows.h>

namespace {
namespace fs = std::filesystem;

auto history_file() {
    return fs::path(AppConfig::config_dir()) / L"recent.txt";
}
bool valid(double pos, double duration) {
    return pos > 0 && pos < duration && std::isfinite(duration);
}

// Lock a separate file because saving replaces the history file itself.
class HistoryLock {
public:
    explicit HistoryLock(const fs::path& path) {
        handle_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) return;
        OVERLAPPED region{};
        if (!LockFileEx(handle_, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &region)) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
    }
    ~HistoryLock() {
        if (handle_ == INVALID_HANDLE_VALUE) return;
        OVERLAPPED region{};
        UnlockFileEx(handle_, 0, 1, 0, &region);
        CloseHandle(handle_);
    }
    HistoryLock(const HistoryLock&) = delete;
    HistoryLock& operator=(const HistoryLock&) = delete;
    explicit operator bool() const { return handle_ != INVALID_HANDLE_VALUE; }

private:
    HANDLE handle_ = INVALID_HANDLE_VALUE;
};

std::vector<RecentVideo> read_history(const fs::path& file) {
    std::ifstream input(file);
    std::vector<RecentVideo> items;
    std::string path;
    double pos, duration;
    while (items.size() < 4 && input >> pos >> duration >> std::quoted(path)) {
        auto wide = utf8_to_utf16(path);
        if (valid(pos, duration) && !completed_position(pos, duration) && fs::path(wide).is_absolute())
            items.push_back({wide, pos, duration});
    }
    return items;
}
}

void RecentVideos::load() {
    const auto file = history_file();
    const HistoryLock lock(file.parent_path() / L"recent.lock");
    if (lock) items_ = read_history(file);
}

bool RecentVideos::remember(const std::wstring& path, double pos, double duration) {
    if (!fs::path(path).is_absolute() || !(duration > 0) || !(pos > 0)) return false;
    const auto file = history_file();
    const HistoryLock lock(file.parent_path() / L"recent.lock");
    if (!lock) return false;
    auto items = read_history(file);
    std::erase_if(items, [&](const RecentVideo& item) { return item.path == path; });
    if (valid(pos, duration) && !completed_position(pos, duration))
        items.insert(items.begin(), {path, pos, duration});
    if (items.size() > 4) items.resize(4);

    std::ostringstream text;
    text << std::setprecision(17);
    for (const auto& item : items)
        text << item.position << ' ' << item.duration << ' ' << std::quoted(utf16_to_utf8(item.path)) << '\n';
    if (!write_file_atomically(file, text.str())) return false;
    items_ = std::move(items);
    return true;
}
