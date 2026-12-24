#ifdef NDEBUG
#undef NDEBUG
#endif

#include "hud_layout.hpp"

#include <cassert>
#include <initializer_list>

namespace {
bool empty(const UiRect& r) { return r.right <= r.left || r.bottom <= r.top; }
bool inside(const UiRect& r, float w, float h) {
    return r.left >= 0 && r.top >= 0 && r.right <= w && r.bottom <= h;
}
}

int main() {
    // Every window size the player allows, from the 480x320 minimum up.
    for (int w = 480; w <= 3840; w += 7) {
        for (int h = 320; h <= 2160; h += 160) {
            const auto width = static_cast<float>(w), height = static_cast<float>(h);
            for (const bool fullscreen : {false, true}) {
                const auto hud = compute_hud_layout({width, height, false, fullscreen});
                for (const auto& r : {hud.play_capsule, hud.scrub_capsule, hud.ctl_capsule,
                                      hud.speed_chip, hud.av_btn, hud.ai_btn, hud.vol_btn, hud.fs_btn}) {
                    assert(!empty(r) && inside(r, width, height));
                }
                assert(hud.play_capsule.right < hud.scrub_capsule.left);
                assert(hud.scrub_capsule.right < hud.ctl_capsule.left);
                assert(empty(hud.pip_close_btn));
            }
            // A maximized window has the same controls as fullscreen.
            const auto full = compute_hud_layout({width, height, false, true, false});
            const auto maximized = compute_hud_layout({width, height, false, false, true});
            assert(maximized.play_capsule.left == full.play_capsule.left);
            assert(maximized.scrub_capsule.left == full.scrub_capsule.left);
            assert(maximized.scrub_capsule.right == full.scrub_capsule.right);
            assert(maximized.ctl_capsule.right == full.ctl_capsule.right);
        }
    }
    const auto mini = compute_hud_layout({480.f, 270.f, true});
    assert(empty(mini.top_bar) && empty(mini.av_btn) && empty(mini.ai_btn) && !empty(mini.pip_close_btn));
    assert(mini.play_capsule.right < mini.scrub_capsule.left);
    assert(mini.scrub_capsule.right < mini.ctl_capsule.left);
}
