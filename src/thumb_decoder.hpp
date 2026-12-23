#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

#include "thumb_cache.hpp"

struct mpv_handle;
struct mpv_render_context;

class ThumbDecoder {
public:
    ThumbDecoder() = default;
    ~ThumbDecoder();

    ThumbDecoder(const ThumbDecoder&) = delete;
    ThumbDecoder& operator=(const ThumbDecoder&) = delete;

    std::optional<ThumbFrame> decode(
        const std::wstring& media_path,
        double seconds,
        int64_t bucket_sec,
        const std::atomic_bool& stop);

    void reset();

private:
    bool ensure_mpv();
    bool read_video_size();
    bool load_media(const std::wstring& media_path, const std::atomic_bool& stop);

    mpv_handle* mpv_ = nullptr;
    mpv_render_context* render_ = nullptr;
    std::wstring loaded_path_;
    int video_w_ = 0;
    int video_h_ = 0;
};
