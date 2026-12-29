#include "timeline_layout.hpp"

#include <algorithm>

TimelineLayout compute_timeline_layout(UiRect capsule, bool pip, double duration, float expansion) {
    const bool times = !pip && capsule.right - capsule.left >= 210.f;
    const float side = pip ? 14.f : 20.f;
    const float hours = duration >= 3600.0 ? 20.f : 0.f;
    const float left = capsule.left + (times ? 72.f + hours : side);
    const float right = capsule.right - (times ? 78.f + hours : side);
    if (right <= left || capsule.bottom <= capsule.top) return {};

    const float t = std::clamp(expansion, 0.f, 1.f);
    const float half = pip ? 1.75f + t : 2.5f + 1.5f * t;
    const float cy = (capsule.top + capsule.bottom) * 0.5f;
    return {{left, cy - half, right, cy + half},
            {left - 8.f, capsule.top + 6.f, right + 8.f, capsule.bottom - 6.f}, times};
}

bool TimelineLayout::contains(float x, float y) const {
    return track.right > track.left && x >= hit_area.left && x <= hit_area.right &&
           y >= hit_area.top && y <= hit_area.bottom;
}

double TimelineLayout::fraction_at(float x) const {
    const float width = track.right - track.left;
    if (width <= 1.f) return 0.0;
    return std::clamp(static_cast<double>(x - track.left) / width, 0.0, 1.0);
}

float TimelineLayout::x_at(double fraction) const {
    return track.left + static_cast<float>(std::clamp(fraction, 0.0, 1.0)) * (track.right - track.left);
}

TimelinePreview compute_timeline_preview(float width, float capsule_top, float anchor_x,
                                         float text_width, std::optional<float> image_aspect) {
    TimelinePreview out;
    const float card_width = image_aspect ? std::max(text_width, 204.f) : text_width;
    const float left = std::clamp(anchor_x - card_width * 0.5f, 12.f, std::max(12.f, width - card_width - 12.f));
    const float bottom = capsule_top - 12.f;
    const float center = left + card_width * 0.5f;
    out.text_x = center - text_width * 0.5f;
    out.text_y = bottom - out.text_height - 3.f;
    out.card = {left, out.text_y - 3.f, left + card_width, bottom};
    if (image_aspect) {
        const float height = std::clamp(192.f / std::clamp(*image_aspect, 0.4f, 2.5f), 76.f, 160.f);
        out.card.top = bottom - height - out.text_height - 16.f;
        out.image = {center - 96.f, out.card.top + 6.f, center + 96.f, out.card.top + 6.f + height};
    }
    return out;
}
