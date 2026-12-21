#pragma once

#include <cstdint>
#include <list>
#include <memory>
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

    // Map entries hold iterators into this instance's LRU list.
    ThumbCache(const ThumbCache&) = delete;
    ThumbCache& operator=(const ThumbCache&) = delete;
    void clear();

    ThumbFramePtr get(int64_t bucket_sec);
    void put(ThumbFramePtr frame);

private:
    size_t max_entries_;
    std::list<int64_t> lru_;
    std::unordered_map<int64_t, std::pair<ThumbFramePtr, std::list<int64_t>::iterator>> map_;
};
