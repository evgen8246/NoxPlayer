#include "hud_layout.hpp"

#include <algorithm>

#include "design_theme.hpp"

namespace {

using namespace design_theme;

constexpr float kCapsuleGap = 12.0f;
constexpr float kSpeedChipWidth = 70.0f;

void place_volume_popover(HudLayout& out, float width, float height) {
    const float center = (out.vol_btn.left + out.vol_btn.right) * 0.5f;
    const float bottom = out.ctl_capsule.top - 8.0f;
    out.vol_popover = {center - width * 0.5f, bottom - height, center + width * 0.5f, bottom};
    out.vol_track = {center - 2.0f, out.vol_popover.top + 14.0f,
                     center + 2.0f, out.vol_popover.bottom - 14.0f};
}

HudLayout mini_window_layout(const HudInput& in) {
    HudLayout out;
    constexpr float cap_h = 38.0f;
    constexpr float side_pad = 12.0f;
    constexpr float gap = 6.0f;
    constexpr float ctl_w = 132.0f;
    const float bottom = in.height - 12.0f;
    const float top = bottom - cap_h;
    out.play_capsule = UiRect{side_pad, top, side_pad + cap_h, bottom};
    out.ctl_capsule = UiRect{in.width - side_pad - ctl_w, top, in.width - side_pad, bottom};
    out.scrub_capsule = UiRect{
        out.play_capsule.right + gap,
        top,
        std::max(out.play_capsule.right + gap + 1.0f, out.ctl_capsule.left - gap),
        bottom
    };
    const float cy = (top + bottom) * 0.5f;
    out.speed_chip = UiRect{out.ctl_capsule.left + 5.0f, cy - 14.0f, out.ctl_capsule.left + 57.0f, cy + 14.0f};
    out.vol_btn    = UiRect{out.ctl_capsule.left + 61.0f, cy - 16.0f, out.ctl_capsule.left + 93.0f, cy + 16.0f};
    out.fs_btn     = UiRect{out.ctl_capsule.left + 96.0f, cy - 16.0f, out.ctl_capsule.left + 128.0f, cy + 16.0f};
    out.pip_close_btn = UiRect{in.width - 38.0f, 10.0f, in.width - 10.0f, 38.0f};
    place_volume_popover(out, 34.0f, 104.0f);
    return out;
}

HudLayout player_layout(const HudInput& in) {
    HudLayout out;
    const bool expanded = in.fullscreen || in.maximized;
    const float inset = expanded ? 0.f : top_inset;
    const float y = expanded ? 0.f : top_y;
    const float right_edge = std::max(inset + 1.f, in.width - inset);
    out.top_bar = {inset, y, right_edge, y + top_height};
    const float right = right_edge - top_right_padding;
    const float buttons_y = y + 7.f;
    const auto button = [&](int from_right) {
        const float x = right - top_button_width * static_cast<float>(from_right);
        return UiRect{x, buttons_y, x + top_button_width, buttons_y + 36.f};
    };
    out.playlist_btn = button(6);
    out.url_btn = button(5);
    out.settings_btn = button(4);
    for (int i = 0; i < 3; ++i) out.win_buttons[i] = button(3 - i);

    const float capsule = in.width < hud_compact_width ? hud_height : hud_capsule;
    const float bottom = in.height - hud_bottom + (capsule - hud_height) * 0.5f;
    const float top = bottom - capsule;
    const float ctl_w = 314.0f;
    const float max_pad = std::clamp(
        (in.width - capsule - ctl_w - 2.0f * kCapsuleGap - 100.0f) * 0.5f,
        12.0f, 160.0f
    );
    float side_pad = std::clamp((in.width - hud_width) * .5f, 12.0f, max_pad);
    if (in.fullscreen) {
        const float normal_scrub_w = in.width - 2.0f * side_pad - capsule - ctl_w - 2.0f * kCapsuleGap;
        const float shrunk_scrub_w = std::min(normal_scrub_w, std::max(140.0f, normal_scrub_w * 0.70f));
        side_pad += (normal_scrub_w - shrunk_scrub_w) * 0.5f;
    }

    out.play_capsule = UiRect{side_pad, top, side_pad + capsule, bottom};
    out.ctl_capsule = UiRect{in.width - side_pad - ctl_w, top, in.width - side_pad, bottom};
    out.scrub_capsule = UiRect{
        out.play_capsule.right + kCapsuleGap,
        top,
        out.ctl_capsule.left - kCapsuleGap,
        bottom
    };

    float x = out.ctl_capsule.left + 8.0f;
    const float cy = (top + bottom) * 0.5f;
    out.speed_chip = UiRect{x, cy - 19.0f, x + kSpeedChipWidth, cy + 19.0f};
    x = out.speed_chip.right + 4.0f;

    auto make_ic = [&](UiRect& r) {
        r = UiRect{x, cy - 22.0f, x + 52.0f, cy + 22.0f};
        x += 56.0f;
    };
    make_ic(out.av_btn);
    make_ic(out.ai_btn);
    make_ic(out.vol_btn);
    make_ic(out.fs_btn);
    place_volume_popover(out, 38.0f, 124.0f);
    return out;
}

} // namespace

HudLayout compute_hud_layout(const HudInput& input) {
    return input.pip ? mini_window_layout(input) : player_layout(input);
}
