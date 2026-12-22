#include "recent.hpp"
#include "app_config.hpp"
#include "win_util.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <windows.h>

namespace {
auto history_file() {
    return std::filesystem::path(AppConfig::config_dir()) / L"recent.txt";
}
bool valid(double pos, double duration) {
    return pos > 0 && pos < duration && std::isfinite(duration);
}
}

void RecentVideos::load() {
    std::ifstream input(history_file());
    std::string path;
    double pos, duration;
    items_.clear();
    while (items_.size() < 4 && input >> pos >> duration >> std::quoted(path)) {
        auto wide = utf8_to_utf16(path);
        if (valid(pos, duration) && std::filesystem::path(wide).is_absolute())
            items_.push_back({wide, pos, duration});
    }
}

void RecentVideos::remember(const std::wstring& path, double pos, double duration) {
    if (path.empty() || !(duration > 0) || !(pos > 0)) return;
    std::erase_if(items_, [&](const RecentVideo& item) { return item.path == path; });
    if (valid(pos, duration) && duration - pos > 0.5)
        items_.insert(items_.begin(), {path, pos, duration});
    if (items_.size() > 4) items_.resize(4);

    const auto file = history_file();
    const auto temp = file.wstring() + L".tmp";
    std::ofstream out{std::filesystem::path(temp)};
    out << std::setprecision(17);
    for (const auto& item : items_)
        out << item.position << ' ' << item.duration << ' ' << std::quoted(utf16_to_utf8(item.path)) << '\n';
    out.close();
    if (out) MoveFileExW(temp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);
}
