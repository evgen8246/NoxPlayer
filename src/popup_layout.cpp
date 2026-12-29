#include "popup_layout.hpp"

#include <algorithm>

PopupLayout compute_popup_layout(const HudLayout& hud, float width, bool pip, ActivePopupMenu menu,
                                 const PlaybackState& state, float progress, float scroll) {
    const float bottom = hud.ctl_capsule.top - 8.f;
    const float available = bottom - (pip ? 10.f : 32.f);
    if (menu == ActivePopupMenu::None || progress <= 0.01f || available <= 12.f) return {};

    PopupLayout out;
    const bool speed = menu == ActivePopupMenu::Speed;
    const bool tracks = menu == ActivePopupMenu::AudioSubtitles;
    out.compact = speed && pip;
    out.row_height = out.compact ? 26.f : 34.f;
    out.header_height = out.compact ? 22.f : 28.f;
    const float w = out.compact ? 128.f : (tracks ? 232.f : 184.f);

    float content;
    if (tracks) {
        // Two extra subtitle entries turn subtitles off or load an external file.
        const auto rows = state.audio_tracks.size() + state.sub_tracks.size() + 2 + state.qualities.size();
        const int sections = state.qualities.empty() ? 2 : 3;
        content = sections * out.header_height + (sections - 1) * out.divider_height + rows * out.row_height;
    } else {
        const auto rows = speed ? kSpeedPresets.size() : kUpscalerPresets.size();
        content = out.header_height + rows * out.row_height;
    }
    float desired = content + 12.f;
    if (tracks) desired = std::clamp(desired, 180.f, 560.f);
    if (speed && !pip) desired = 244.f;

    const auto& anchor = speed ? hud.speed_chip : (tracks ? hud.av_btn : hud.ai_btn);
    const float center = (anchor.left + anchor.right) * 0.5f;
    const float left = std::clamp(center - w * 0.5f, 12.f, std::max(12.f, width - w - 12.f));
    const float top = bottom - std::min(desired, available);
    out.panel = {left, top, left + w, bottom};
    out.clip = {left + 4.f, top + 6.f, left + w - 4.f, bottom - 6.f};
    out.scroll = std::clamp(scroll, 0.f, std::max(0.f, content - (out.clip.bottom - out.clip.top)));
    const float t = std::clamp(progress, 0.f, 1.f);
    out.opacity = t;
    out.transform = {0.88f + 0.12f * t, left + w * (speed ? 0.78f : 0.86f), bottom, (1.f - t) * 10.f};
    out.hit_panel = out.transform.map(out.panel);
    return out;
}

std::optional<UiRect> PopupLayout::hit_bounds(UiRect row) const {
    row.top = std::max(row.top, clip.top);
    row.bottom = std::min(row.bottom, clip.bottom);
    if (row.bottom <= row.top) return {};
    return transform.map(row);
}

void PopupLines::update(const PopupLayout& layout, ActivePopupMenu menu, const PlaybackState& state, int upscaler) {
    lines_.clear();
    if (layout.opacity <= 0.f) return;

    float y = layout.clip.top - layout.scroll;
    const auto& panel = layout.panel;
    const auto header = [&](const wchar_t* title) {
        const UiRect bounds{panel.left, y, panel.right, y + layout.header_height};
        if (bounds.bottom > layout.clip.top && bounds.top < layout.clip.bottom)
            lines_.push_back({PopupLine::Kind::Heading, bounds, title});
        y = bounds.bottom;
    };
    const auto divider = [&] {
        const UiRect bounds{panel.left + 16.f, y + 6.f, panel.right - 16.f, y + 7.f};
        if (bounds.bottom > layout.clip.top && bounds.top < layout.clip.bottom)
            lines_.push_back({PopupLine::Kind::Divider, bounds, {}});
        y += layout.divider_height;
    };
    const auto row = [&](PopupAction action, double speed, int64_t id, const std::wstring& label,
                         const std::wstring& hint, bool checked) {
        const auto bounds = layout.row_at(y);
        y = bounds.bottom;
        if (auto hit = layout.hit_bounds(bounds))
            lines_.push_back({PopupLine::Kind::Option, bounds, label, hint, checked, {action, speed, id}, *hit});
    };
    visit_popup_content(menu, state, upscaler, header, row, divider);
}

const PopupLine* PopupLines::at(float x, float y) const {
    for (const auto& line : lines_) {
        if (line.kind != PopupLine::Kind::Option) continue;
        const auto& r = line.hit;
        if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom) return &line;
    }
    return nullptr;
}
