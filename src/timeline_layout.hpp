#pragma once

#include <optional>

#include "hud_layout.hpp"

struct TimelineLayout {
    UiRect track{}, hit_area{};
    bool show_times{};

    bool contains(float x, float y) const;
    double fraction_at(float x) const;
    float x_at(double fraction) const;
};

TimelineLayout compute_timeline_layout(UiRect capsule, bool pip, double duration, float expansion);

struct TimelinePreview {
    static constexpr float text_height = 24.f;
    UiRect card{}, image{};
    float text_x{}, text_y{};
};

TimelinePreview compute_timeline_preview(float width, float capsule_top, float anchor_x,
                                         float text_width, std::optional<float> image_aspect);
