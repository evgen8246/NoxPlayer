#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

#include "thumb_cache.hpp"
#include "thumbnail_request.hpp"

class ThumbGenerator {
public:
    ThumbGenerator() = default;
    ~ThumbGenerator();

    ThumbGenerator(const ThumbGenerator&) = delete;
    ThumbGenerator& operator=(const ThumbGenerator&) = delete;

    void start(std::function<void()> notify_ready);
    void set_media(std::wstring_view path);
    void request_thumbnail(double seconds, int64_t bucket_step_sec = 5);
    ThumbFramePtr try_get_cached(double seconds, int64_t bucket_step_sec = 5);
    void shutdown();

private:
    void worker_loop(const std::function<void()>& notify_ready);
    void refresh_ffmpeg_status_locked();
    std::mutex mtx_;
    std::condition_variable cv_;
    std::thread worker_;
    std::atomic_bool stop_{false};

    std::wstring media_path_;
    uint64_t media_generation_ = 0;
    std::optional<ThumbnailRequest> pending_;
    std::wstring ffmpeg_path_;

    ThumbCache cache_{128};
};
