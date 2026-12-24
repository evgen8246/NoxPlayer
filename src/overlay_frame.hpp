#pragma once

#include <utility>

// UI-thread state. Capture may pump messages while a frame is in progress.
class OverlayFrame {
public:
    struct Geometry {
        unsigned width = 0;
        unsigned height = 0;
        float dpi = 0;
    };

    bool begin() {
        if (active_) {
            repaint_ = true;
            return false;
        }
        active_ = true;
        return true;
    }

    bool finish() {
        active_ = false;
        return std::exchange(repaint_, false);
    }

    void queue_size(unsigned width, unsigned height) {
        pending_.width = width;
        pending_.height = height;
        if (active_ && width) repaint_ = true;
    }

    void queue_dpi(float dpi) {
        pending_.dpi = dpi;
        if (active_ && dpi > 0) repaint_ = true;
    }

    float take_dpi() { return std::exchange(pending_.dpi, 0.0f); }
    Geometry take_size() {
        return {std::exchange(pending_.width, 0u), std::exchange(pending_.height, 0u)};
    }
    bool geometry_changed() const { return pending_.width || pending_.dpi; }

private:
    Geometry pending_;
    bool active_ = false;
    bool repaint_ = false;
};
