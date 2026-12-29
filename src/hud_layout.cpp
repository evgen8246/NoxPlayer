#include "hud_layout.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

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
    if (expanded) {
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

HomeLayout compute_home_layout(float w, float h, float toolbar_bottom) {
    // Keep the header below the fixed toolbar. Only compact windows need smaller text.
    const float start = toolbar_bottom + 22.f;
    const float scale = std::min({1.f, w / 800.f, (h - start) / 412.f});
    if (scale <= 0) return {};
    const float width = std::min(1152.f, w * .9f / scale);
    const float left = (w - width * scale) * .5f;
    const float room = std::clamp(((h - start) / scale - 412.f) / 220.f, 0.f, 1.f);
    const float gap = std::lerp(16.f, 24.f, room);
    const float card_width = (width - 3 * gap) / 4;
    const float card_top = std::lerp(64.f, 96.f, room);
    const float card_height = std::lerp(100.f, 168.f, room);
    const float drop_top = card_top + card_height + std::lerp(74.f, 120.f, room);
    const float drop_height = std::lerp(144.f, 200.f, room);
    auto box = [&](float x, float y, float dx, float dy) {
        return UiRect{left + x * scale, start + y * scale,
                     left + (x + dx) * scale, start + (y + dy) * scale};
    };
    HomeLayout out{};
    out.scale = scale;
    out.heading = box(0, 0, width-352, 44);
    out.url = box(width-336, 0, 168, 44);
    out.file = box(width-156, 0, 156, 44);
    out.empty_row = box(0, card_top, width, card_height);
    for (size_t i = 0; i < std::size(out.cards); ++i) {
        auto& card = out.cards[i];
        const float x = (card_width + gap) * static_cast<float>(i);
        const float bottom = card_top + card_height;
        card.bounds = box(x, card_top, card_width, card_height+50);
        card.frame = box(x, card_top, card_width, card_height);
        card.progress = box(x+12, bottom-14, card_width-24, 4);
        card.title = box(x, bottom+10, card_width, 19);
        card.remaining = box(x, bottom+32, card_width, 17);
    }
    out.drop = box(0, drop_top, width, drop_height);
    const float center = drop_top + drop_height * .5f;
    out.prompt = box(0, center-5, width, 24);
    out.formats = box(0, center+29, width, 18);
    return out;
}

namespace {
bool contains(const UiRect& r, float x, float y) {
    return r.left < r.right && r.top < r.bottom &&
           x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}
}

HudButton top_button_at(const HudLayout& hud, float x, float y) {
    if (contains(hud.playlist_btn, x, y)) return HudButton::Playlist;
    if (contains(hud.url_btn, x, y)) return HudButton::Url;
    if (contains(hud.settings_btn, x, y)) return HudButton::Settings;
    if (contains(hud.win_buttons[0], x, y)) return HudButton::Minimize;
    if (contains(hud.win_buttons[1], x, y)) return HudButton::Maximize;
    if (contains(hud.win_buttons[2], x, y)) return HudButton::Close;
    return HudButton::None;
}

HudButton playback_button_at(const HudLayout& hud, float x, float y) {
    if (contains(hud.pip_close_btn, x, y)) return HudButton::ClosePip;
    if (contains(hud.play_capsule, x, y)) return HudButton::Play;
    if (contains(hud.speed_chip, x, y)) return HudButton::Speed;
    if (contains(hud.av_btn, x, y)) return HudButton::Tracks;
    if (contains(hud.ai_btn, x, y)) return HudButton::Upscaler;
    if (contains(hud.vol_btn, x, y)) return HudButton::Volume;
    if (contains(hud.fs_btn, x, y)) return HudButton::Fullscreen;
    return HudButton::None;
}

HudTarget home_target_at(const HomeLayout& home, std::size_t count, float x, float y) {
    if (contains(home.url, x, y)) return {HudButton::HomeUrl};
    if (contains(home.file, x, y)) return {HudButton::File};
    if (contains(home.drop, x, y)) return {HudButton::Drop};
    for (std::size_t i = 0; i < count && i < std::size(home.cards); ++i) {
        if (contains(home.cards[i].bounds, x, y)) return {HudButton::Card, i};
    }
    return {};
}

PlaylistLayout compute_playlist_layout(float width, float height, float controls_top,
                                       float progress, std::size_t count, float scroll) {
    if (progress <= 0.01f) return {};
    const float remaining = 1.f - std::clamp(progress, 0.f, 1.f);
    const float t = 1.f - remaining * remaining * remaining;
    const float pw = std::min(design_theme::playlist_width, std::max(200.f, width - 24.f));
    const float left = width - pw - 12.f + (1.f - t) * (pw + 24.f);
    const float right = left + pw;
    constexpr float top = 76.f;
    const float limit = controls_top > 120.f ? controls_top - 12.f : height - 16.f;
    const float bottom = std::min(top + design_theme::playlist_height, limit);
    PlaylistLayout out;
    out.opacity = t;
    out.panel = {left, top, right, bottom};
    out.clip = {left + 6.f, top + 38.f, right - 6.f, bottom - 50.f};
    out.viewport = PlaylistViewport(out.clip.top, out.clip.bottom, count, scroll);
    const float middle = left + pw * 0.5f;
    out.add = {left + 8.f, bottom - 40.f, middle - 4.f, bottom - 8.f};
    out.clear = {middle + 4.f, out.add.top, right - 8.f, out.add.bottom};
    return out;
}

HudTarget PlaylistLayout::target_at(float x, float y) const {
    if (contains(add, x, y)) return {HudButton::Add};
    if (contains(clear, x, y)) return {HudButton::Clear};
    if (contains(clip, x, y)) {
        if (auto row = viewport.hit_test(y)) return {HudButton::Row, *row};
    }
    return {};
}

UiRect PopupTransform::map(UiRect rect) const {
    const auto x = [&](float v) { return pivot_x + (v - pivot_x) * scale; };
    const auto y = [&](float v) { return pivot_y + (v - pivot_y) * scale + offset_y; };
    return {x(rect.left), y(rect.top), x(rect.right), y(rect.bottom)};
}
