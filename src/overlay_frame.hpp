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

    bool defer_size(unsigned width, unsigned height, bool changed) {
        pending_.width = active_ && changed ? width : 0;
        pending_.height = active_ && changed ? height : 0;
        if (pending_.width) repaint_ = true;
        return active_;
    }

    bool defer_dpi(float dpi, bool changed) {
        pending_.dpi = active_ && changed ? dpi : 0;
        if (pending_.dpi) repaint_ = true;
        return active_;
    }

    Geometry take_geometry() { return std::exchange(pending_, Geometry{}); }
    bool geometry_changed() const { return pending_.width || pending_.dpi; }

private:
    Geometry pending_;
    bool active_ = false;
    bool repaint_ = false;
};
