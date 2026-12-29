#pragma once

#include <algorithm>
#include <array>
#include <cmath>

struct RamCachePreset {
    int total_mb;
    int readahead_seconds;
    const wchar_t* label;

    constexpr int forward_mb() const { return total_mb * 3 / 4; }
    constexpr int backward_mb() const { return total_mb - forward_mb(); }
};

inline constexpr std::array kRamCachePresets{
    RamCachePreset{64,   120, L"64 МБ (слабые ПК, ~2 мин)"},
    RamCachePreset{256,  300, L"256 МБ (экономный, ~5 мин)"},
    RamCachePreset{512,  600, L"512 МБ (сбалансированный, ~10 мин)"},
    RamCachePreset{1024, 600, L"1 ГБ (максимальный, 10 мин HLS)"},
};

constexpr const RamCachePreset& ram_cache_preset(int mb) {
    for (const auto& preset : kRamCachePresets) {
        if (mb <= preset.total_mb) return preset;
    }
    return kRamCachePresets.back();
}

inline constexpr std::array kSpeedPresets{0.5, 0.75, 1.0, 1.25, 1.5, 2.0};

inline double clamp_playback_speed(double speed) {
    if (!std::isfinite(speed)) return 1.0;
    return std::round(std::clamp(speed, 0.5, 2.0) * 4.0) / 4.0;
}

inline constexpr double kMaxVolume = 150.0;

inline double clamp_volume(double volume) {
    return std::isfinite(volume) ? std::clamp(volume, 0.0, kMaxVolume) : 100.0;
}

inline double clamp_zoom(double zoom) {
    return std::isfinite(zoom) ? std::clamp(zoom, -1.0, 2.0) : 0.0;
}

// mpv video-zoom is measured in powers of two.
inline double zoom_from_percent(double percent) {
    return std::isfinite(percent) && percent > 0.0 ? clamp_zoom(std::log2(percent / 100.0)) : 0.0;
}

inline int zoom_percent(double zoom) {
    return static_cast<int>(std::lround(std::exp2(clamp_zoom(zoom)) * 100.0));
}

struct UpscalerPreset {
    int id;
    const wchar_t* label;
};

inline constexpr std::array kUpscalerPresets{
    UpscalerPreset{0, L"Выкл."},
    UpscalerPreset{1, L"Быстро"},
    UpscalerPreset{2, L"Баланс"},
    UpscalerPreset{3, L"Качество"},
    UpscalerPreset{4, L"Максимум"},
};

inline constexpr int clamp_upscaler_preset(int preset) {
    return std::clamp(preset, 0, static_cast<int>(kUpscalerPresets.size()) - 1);
}

inline constexpr const wchar_t* upscaler_preset_label(int preset) {
    return kUpscalerPresets[static_cast<size_t>(clamp_upscaler_preset(preset))].label;
}
