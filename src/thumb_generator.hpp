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

class ThumbGenerator {
public:
    ThumbGenerator();
    ~ThumbGenerator();

    ThumbGenerator(const ThumbGenerator&) = delete;
    ThumbGenerator& operator=(const ThumbGenerator&) = delete;

    void set_media(std::wstring_view path, double duration_sec);
    void request_thumbnail(double seconds, int64_t bucket_step_sec = 5);
    ThumbFramePtr try_get_cached(double seconds, int64_t bucket_step_sec = 5);
    void shutdown();

    std::function<void(ThumbFramePtr)> on_thumb_ready_bg;

private:
    enum class FfmpegStatus { Unknown, Available, Missing };

    void worker_loop();
    void refresh_ffmpeg_status_locked();
    std::wstring build_ffmpeg_command(const std::wstring& ffmpeg_path,
                                      const std::wstring& media_path,
                                      double sec) const;
    std::optional<ThumbFrame> decode_frame_ffmpeg(const std::wstring& ffmpeg_path,
                                                  const std::wstring& media_path,
                                                  double sec,
                                                  int64_t bucket_sec,
                                                  void* wic_factory_ptr);

    std::mutex mtx_;
    std::condition_variable cv_;
    std::thread worker_;
    std::atomic_bool stop_{false};

    std::wstring media_path_;
    double duration_sec_ = 0.0;
    bool is_local_file_ = false;
    bool has_pending_ = false;
    double pending_sec_ = 0.0;
    int64_t pending_bucket_ = -1;
    int64_t last_step_ = 5;

    FfmpegStatus ffmpeg_status_ = FfmpegStatus::Unknown;
    std::wstring ffmpeg_path_;

    ThumbCache cache_{128};
};
