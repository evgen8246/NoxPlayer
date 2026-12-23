#include "thumb_generator.hpp"
#include "thumb_decoder.hpp"

#include <utility>

void ThumbGenerator::set_ready_callback(std::function<void()> notify_ready) {
    notify_ready_ = std::move(notify_ready);
}

ThumbGenerator::~ThumbGenerator() {
    shutdown();
}

void ThumbGenerator::shutdown() {
    {
        std::lock_guard lock(mtx_);
        stop_.store(true, std::memory_order_release);
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void ThumbGenerator::set_media(std::wstring_view path) {
    std::lock_guard lock(mtx_);
    ++media_generation_;
    pending_.reset();
    cache_.clear();
    media_path_.clear();
    if (!supports_thumbnails(path)) return;
    media_path_.assign(path);
}

ThumbFramePtr ThumbGenerator::try_get_cached(double seconds, int64_t bucket_step_sec) {
    std::lock_guard lock(mtx_);
    return cache_.get(ThumbnailRequest::at(seconds, bucket_step_sec).bucket);
}

void ThumbGenerator::request_thumbnail(double seconds, int64_t bucket_step_sec) {
    std::lock_guard lock(mtx_);
    if (media_path_.empty() || stop_.load(std::memory_order_relaxed)) return;
    const auto request = ThumbnailRequest::at(seconds, bucket_step_sec);
    if (cache_.get(request.bucket)) return;
    if (!worker_.joinable()) {
        worker_ = std::thread([this, notify = notify_ready_] { worker_loop(notify); });
    }
    pending_ = request;
    cv_.notify_one();
}

void ThumbGenerator::worker_loop(const std::function<void()>& notify_ready) {
    ThumbDecoder decoder;

    while (!stop_.load(std::memory_order_acquire)) {
        std::wstring media_path;
        ThumbnailRequest request{};
        uint64_t generation = 0;

        {
            std::unique_lock lock(mtx_);
            cv_.wait(lock, [this]() {
                return stop_.load(std::memory_order_acquire) || pending_.has_value();
            });
            if (stop_.load(std::memory_order_acquire)) break;

            request = *pending_;
            pending_.reset();
            if (cache_.get(request.bucket)) continue;
            media_path = media_path_;
            generation = media_generation_;
        }

        if (stop_.load(std::memory_order_acquire)) break;
        auto frame = decoder.decode(media_path, request.seconds, request.bucket, stop_);
        if (stop_.load(std::memory_order_acquire) || !frame.has_value()) continue;

        auto shared = std::make_shared<const ThumbFrame>(std::move(*frame));
        bool still_same_media = false;
        {
            std::lock_guard lock(mtx_);
            if (generation == media_generation_) {
                cache_.put(shared);
                still_same_media = true;
            }
        }

        if (still_same_media && !stop_.load(std::memory_order_acquire) && notify_ready) {
            notify_ready();
        }
    }
}
