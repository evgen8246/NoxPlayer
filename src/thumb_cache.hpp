#pragma once

#include <cstdint>
#include <list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct ThumbFrame {
    int width = 0;
    int height = 0;
    int64_t bucket_sec = -1;
    std::vector<uint8_t> bgra;
};

using ThumbFramePtr = std::shared_ptr<const ThumbFrame>;

class ThumbCache {
public:
    explicit ThumbCache(size_t max_entries = 128);

    void clear();
    void set_media_key(const std::wstring& key);

    ThumbFramePtr get(int64_t bucket_sec);
    void put(ThumbFramePtr frame);

private:
    size_t max_entries_;
    std::wstring media_key_;
    std::list<int64_t> lru_;
    std::unordered_map<int64_t, std::pair<ThumbFramePtr, std::list<int64_t>::iterator>> map_;
};
