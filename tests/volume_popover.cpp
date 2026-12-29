#ifdef NDEBUG
#undef NDEBUG
#endif

#include "volume_popover.hpp"

#include <cassert>
#include <cmath>

static void exercise(const HudLayout& hud) {
    const auto& track = hud.vol_track;
    const float x = (track.left + track.right) * 0.5f;
    const float button_y = (hud.vol_btn.top + hud.vol_btn.bottom) * 0.5f;
    const float gap_y = (hud.vol_btn.top + hud.vol_popover.bottom) * 0.5f;
    const float middle = (track.top + track.bottom) * 0.5f;

    assert(VolumePopover::value_at(track, track.top - 20) == kMaxVolume);
    assert(VolumePopover::value_at(track, track.bottom + 20) == 0);
    assert(VolumePopover::value_at(track, middle) == 75);
    assert(VolumePopover::thumb_y(track, 160, false) == track.top);
    assert(VolumePopover::thumb_y(track, 120, true) == track.bottom);
    for (double value : {0., 37., 75., 100., 150.}) {
        const auto y = VolumePopover::thumb_y(track, value, false);
        assert(std::abs(VolumePopover::value_at(track, y) - value) < 0.001);
    }

    VolumePopover panel;
    panel.move(hud, x, middle);
    assert(!panel.visible() && !panel.begin_drag(hud, x, middle));
    panel.move(hud, x, button_y);
    assert(panel.visible() && !panel.begin_drag(hud, x, button_y));
    panel.move(hud, x, gap_y);
    assert(panel.visible() && !panel.begin_drag(hud, x, gap_y));
    panel.move(hud, x, middle);
    assert(panel.begin_drag(hud, x, middle));
    panel.move(hud, x - 90, middle);
    panel.leave();
    assert(panel.visible() && panel.dragging());
    panel.end_drag();
    assert(!panel.visible() && !panel.dragging());

    panel.move(hud, x, button_y);
    assert(panel.begin_drag(hud, x, track.bottom));
    panel.move(hud, x, track.top);
    panel.end_drag();
    assert(panel.visible() && !panel.dragging());
    panel.move(hud, hud.vol_popover.left - 5, middle);
    assert(!panel.visible());
}

int main() {
    exercise(compute_hud_layout({960, 600}));
    exercise(compute_hud_layout({1920, 1080, false, true}));
    exercise(compute_hud_layout({480, 270, true}));
    assert(VolumePopover::value_at({}, 0) == 100);
}
