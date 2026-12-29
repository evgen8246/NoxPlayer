#pragma once

#include <algorithm>

struct WindowBounds {
    int x, y, width, height;
};

// All coordinates use the same coordinate space as the supplied work area.
inline WindowBounds fit_window_bounds(WindowBounds saved, WindowBounds work, unsigned dpi) {
    if (work.width <= 0 || work.height <= 0) return saved;
    const auto scale = [dpi](int value) { return (value * static_cast<int>(dpi ? dpi : 96) + 48) / 96; };
    saved.width = std::clamp(saved.width, std::min(scale(800), work.width), work.width);
    saved.height = std::clamp(saved.height, std::min(scale(500), work.height), work.height);
    saved.x = std::clamp(saved.x, work.x, work.x + work.width - saved.width);
    saved.y = std::clamp(saved.y, work.y, work.y + work.height - saved.height);
    return saved;
}
