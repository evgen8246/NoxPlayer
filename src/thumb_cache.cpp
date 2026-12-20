#include "thumb_cache.hpp"

ThumbCache::ThumbCache(size_t max_entries)
    : max_entries_(max_entries == 0 ? 1 : max_entries) {}

void ThumbCache::clear() {
    lru_.clear();
    map_.clear();
}

void ThumbCache::set_media_key(const std::wstring& key) {
    if (media_key_ == key) return;
    media_key_ = key;
    clear();
}

ThumbFramePtr ThumbCache::get(int64_t bucket_sec) {
    auto it = map_.find(bucket_sec);
    if (it == map_.end()) return nullptr;

    lru_.splice(lru_.begin(), lru_, it->second.second);
    return it->second.first;
}

void ThumbCache::put(ThumbFramePtr frame) {
    if (!frame || frame->bucket_sec < 0) return;

    const int64_t key = frame->bucket_sec;
    auto it = map_.find(key);
    if (it != map_.end()) {
        it->second.first = std::move(frame);
        lru_.splice(lru_.begin(), lru_, it->second.second);
        return;
    }

    if (map_.size() >= max_entries_) {
        const int64_t evict = lru_.back();
        lru_.pop_back();
        map_.erase(evict);
    }

    lru_.push_front(key);
    map_.emplace(key, std::make_pair(std::move(frame), lru_.begin()));
}
