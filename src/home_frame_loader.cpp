#include "home_frame_loader.hpp"

#include <utility>

#include "thumb_decoder.hpp"
#include "thumbnail_request.hpp"

HomeFrameLoader::~HomeFrameLoader() {
    shutdown();
}

void HomeFrameLoader::request(std::vector<RecentVideo> items, std::function<void()> notify) {
    std::lock_guard lock(mutex_);
    if (stopping_) return;
    cancelled_ = true;
    ready_.clear();
    pending_ = std::move(items);
    notify_ = std::move(notify);
    if (pending_.empty()) return;
    if (!worker_.joinable()) worker_ = std::thread(&HomeFrameLoader::run, this);
    changed_.notify_one();
}

void HomeFrameLoader::cancel() {
    request({}, {});
}

void HomeFrameLoader::shutdown() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        cancelled_ = true;
        ready_.clear();
        pending_.clear();
    }
    changed_.notify_one();
    if (worker_.joinable()) worker_.join();
}

std::vector<HomeFrameLoader::Result> HomeFrameLoader::take_ready() {
    std::lock_guard lock(mutex_);
    return std::exchange(ready_, {});
}

void HomeFrameLoader::run() {
    for (;;) {
        std::unique_lock lock(mutex_);
        changed_.wait(lock, [this] { return stopping_ || !pending_.empty(); });
        if (stopping_) return;
        auto items = std::exchange(pending_, {});
        auto notify = std::move(notify_);
        // Only this worker resets cancellation, after the previous batch has finished.
        cancelled_ = false;
        lock.unlock();

        ThumbDecoder decoder;
        for (const auto& item : items) {
            if (cancelled_) break;
            if (!supports_thumbnails(item.path)) continue;
            auto frame = decoder.decode(item.path, item.position, 0, cancelled_);
            if (!frame) continue;
            {
                std::lock_guard publish(mutex_);
                if (cancelled_) break;
                ready_.push_back({item.path, std::make_shared<const ThumbFrame>(std::move(*frame))});
            }
            if (notify) notify();
        }
    }
}
