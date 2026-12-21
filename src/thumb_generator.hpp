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

struct IWICImagingFactory;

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
    enum class FfmpegStatus { Unknown, Available, Missing };

    void worker_loop(const std::function<void()>& notify_ready);
    void refresh_ffmpeg_status_locked();
    std::optional<ThumbFrame> decode_frame_ffmpeg(const std::wstring& ffmpeg_path,
                                                  const std::wstring& media_path,
                                                  double sec,
                                                  int64_t bucket_sec,
                                                  IWICImagingFactory* wic_factory);

    std::mutex mtx_;
    std::condition_variable cv_;
    std::thread worker_;
    std::atomic_bool stop_{false};

    std::wstring media_path_;
    uint64_t media_generation_ = 0;
    bool is_local_file_ = false;
    bool has_pending_ = false;
    double pending_sec_ = 0.0;
    int64_t pending_bucket_ = -1;

    FfmpegStatus ffmpeg_status_ = FfmpegStatus::Unknown;
    std::wstring ffmpeg_path_;

    ThumbCache cache_{128};
};
