#pragma once

#include <optional>
#include <string>
#include <vector>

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

struct PopupCommand {
    PopupAction action;
    double speed;
    int64_t track_id;
};

// A frame owns only visible labels. Replacing a track list cannot invalidate them.
struct PopupLine {
    enum class Kind { Heading, Divider, Option };
    Kind kind;
    UiRect bounds;
    std::wstring label;
    std::wstring hint{};
    bool checked{};
    PopupCommand command{};
    UiRect hit{};
};

class PopupLines {
public:
    void update(const PopupLayout& layout, ActivePopupMenu menu, const PlaybackState& state, int upscaler);
    const std::vector<PopupLine>& visible() const { return lines_; }
    const PopupLine* at(float x, float y) const;

private:
    std::vector<PopupLine> lines_;
};
