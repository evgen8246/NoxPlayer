#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// A separate address of the same video in another resolution.
struct StreamVariant {
    std::wstring label;
    std::wstring url;
};

struct VideoTrack {
    int64_t id = 0;
    int height = 0;
    int64_t bitrate = 0;  // From a HLS master playlist, bits per second.
    bool selected = false;
};

// One line of the quality menu: either another address or a track of this one.
struct QualityOption {
    std::wstring label;
    std::wstring url;      // Empty for a track.
    int64_t video_id = 0;
    int64_t bitrate = 0;
    bool selected = false;
};

// "label<TAB>url" lines from the browser extension; bad lines are dropped.
std::vector<StreamVariant> parse_variants(std::wstring_view text);

// Best first. Empty when there is nothing to choose between.
std::vector<QualityOption> quality_options(const std::vector<StreamVariant>& variants,
    std::wstring_view current_url, const std::vector<VideoTrack>& tracks);
