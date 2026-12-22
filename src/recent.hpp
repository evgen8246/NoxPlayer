#pragma once
#include <string>
#include <vector>

struct RecentVideo {
    std::wstring path;
    double position;
    double duration;
};

class RecentVideos {
public:
    void load();
    void remember(const std::wstring& path, double position, double duration);
    const auto& items() const { return items_; }
private:
    std::vector<RecentVideo> items_;
};
