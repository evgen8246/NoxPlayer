#pragma once

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "quality.hpp"

struct TrackInfo {
    int64_t id = 0;
    std::wstring type;     // "audio" / "sub"
    std::wstring title;
    std::wstring lang;
    std::wstring channels; // "Стерео", "5.1" и т.д.
    bool selected = false;
};

struct ChapterInfo {
    double time = 0.0;
    std::wstring title;
};

struct CacheRange {
    double start;
    double end;
    bool operator==(const CacheRange&) const = default;
};

struct PlaybackState {
    bool has_media = false;
    bool paused = true;
    bool muted = false;
    bool paused_for_cache = false;
    int64_t cache_buffering_state = 100;
    double time_pos = 0.0;
    double duration = 0.0;
    double volume = 100.0;
    double speed = 1.0;
    double zoom = 0.0;
    std::wstring media_title;
    std::vector<TrackInfo> audio_tracks;
    std::vector<TrackInfo> sub_tracks;
    std::vector<ChapterInfo> chapters;
    std::vector<QualityOption> qualities;
    std::vector<CacheRange> cache_ranges;

    double position_fraction() const {
        return duration > 0 ? std::clamp(time_pos / duration, 0.0, 1.0) : 0.0;
    }
};
