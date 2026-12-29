#pragma once

#include "hud_layout.hpp"
#include "playback_options.hpp"

// Mouse capture belongs to the overlay. The slider stays visible during a drag,
// even when the pointer moves outside the window.
class VolumePopover {
public:
    bool visible() const { return hovered_ || dragging_; }
    bool dragging() const { return dragging_; }

    bool hover_at(const HudLayout& hud, float x, float y) const {
        if (playback_button_at(hud, x, y) == HudButton::Volume) return true;
        // Only an open slider can be reached across the gap above the button.
        const auto& panel = hud.vol_popover;
        return visible() && x >= panel.left - 4.f && x <= panel.right + 4.f &&
               y >= panel.top - 4.f && y <= hud.vol_btn.bottom;
    }

    void move(const HudLayout& hud, float x, float y) { hovered_ = hover_at(hud, x, y); }
    void leave() { hovered_ = false; }

    bool begin_drag(const HudLayout& hud, float x, float y) {
        const auto& panel = hud.vol_popover;
        if (!visible() || x < panel.left || x > panel.right || y < panel.top || y > panel.bottom)
            return false;
        dragging_ = true;
        return true;
    }
    void end_drag() { dragging_ = false; }

    static double value_at(const UiRect& track, float y) {
        const float height = track.bottom - track.top;
        if (height <= 1.f) return 100.0;
        return clamp_volume(kMaxVolume * (track.bottom - y) / height);
    }

    static float thumb_y(const UiRect& track, double volume, bool muted) {
        const double fraction = muted ? 0.0 : clamp_volume(volume) / kMaxVolume;
        return track.bottom - static_cast<float>(fraction) * (track.bottom - track.top);
    }

private:
    bool hovered_ = false;
    bool dragging_ = false;
};
