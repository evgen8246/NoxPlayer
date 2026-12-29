#pragma once

#include "hud_layout.hpp"
#include "popup_content.hpp"

struct PopupLayout {
    UiRect panel{}, clip{}, hit_panel{};
    PopupTransform transform{};
    float opacity{}, scroll{}, row_height{}, header_height{};
    bool compact{};
    static constexpr float divider_height = 13.f;

    UiRect row_at(float y) const {
        return {panel.left + 6.f, y, panel.right - 6.f, y + row_height};
    }

    std::optional<UiRect> hit_bounds(UiRect row) const;
};

PopupLayout compute_popup_layout(const HudLayout& hud, float width, bool pip, ActivePopupMenu menu,
                                 const PlaybackState& state, float progress, float scroll);
