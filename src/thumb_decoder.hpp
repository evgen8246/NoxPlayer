#pragma once

#include <atomic>
#include <optional>
#include <string>

#include "thumb_cache.hpp"

struct IWICImagingFactory;

std::optional<ThumbFrame> decode_thumbnail(
    const std::wstring& ffmpeg_path, const std::wstring& media_path, double seconds,
    int64_t bucket, IWICImagingFactory* wic_factory, const std::atomic_bool& stop);
