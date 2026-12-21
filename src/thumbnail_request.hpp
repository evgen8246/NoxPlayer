#pragma once

#include <cmath>
#include <cstdint>
#include <string_view>

struct ThumbnailRequest {
    double seconds;
    int64_t bucket;

    static ThumbnailRequest at(double seconds, int64_t step = 5) {
        if (step <= 0) step = 1;
        if (!std::isfinite(seconds) || seconds < 0 || seconds >= 0x1p63) seconds = 0;
        return {seconds, (static_cast<int64_t>(seconds) / step) * step};
    }
};

inline bool supports_thumbnails(std::wstring_view path) {
    return !path.empty() && path.find(L"://") == path.npos;
}
