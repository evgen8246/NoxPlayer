#ifdef NDEBUG
#undef NDEBUG
#endif

#include "hud_animation.hpp"
#include "popup_layout.hpp"
#include "timeline_layout.hpp"

#include <cassert>

int main() {
    using namespace std::chrono_literals;
    const auto near_value = [](float a, float b) { return std::abs(a - b) < 0.00001f; };
    HudAnimation motion;
    auto now = HudAnimation::Clock::time_point{};
    const HudAnimation::Targets open{true, true, true};
    const HudAnimation::Targets closed{false, false, false};
    assert(motion.start() && !motion.start());
    motion.advance(now, open);
    assert(near_value(motion.popup(), 0.1f) && motion.scrub() == 0.125f);
    motion.advance(now += 1s, open);
    assert(near_value(motion.popup(), 42.f / 80.f) && motion.scrub() == 42.f / 64.f);
    motion.advance(now += 22ms, open);
    assert(motion.scrub() == 1 && motion.popup() < 1 && motion.running());
    motion.advance(now += 16ms, open);
    assert(motion.popup() == 1 && motion.playlist() < 1 && motion.running());

    // Reversing one transition does not restart the others.
    assert(!motion.start());
    motion.advance(now += 16ms, {false, true, true});
    assert(near_value(motion.popup(), 0.8f) && motion.scrub() == 1 && motion.playlist() > 0.39f);
    for (int i = 0; i < 9; ++i) motion.advance(now += 16ms, open);
    assert(!motion.running() && motion.playlist() == 1 && motion.popup() == 1);

    // A paused video may never request another frame after the last transition.
    assert(motion.start());
    motion.advance(now += 1s, closed);
    assert(motion.scrub() == 0.875f);
    for (int i = 0; i < 15; ++i) motion.advance(now += 16ms, closed);
    assert(!motion.running());
    const auto hud = compute_hud_layout({960, 600});
    const auto menu = compute_popup_layout(hud, 960, false, ActivePopupMenu::Speed, {}, motion.popup(), 0);
    const auto drawer = compute_playlist_layout(960, 600, hud.ctl_capsule.top, motion.playlist(), 1, 0);
    const auto timeline = compute_timeline_layout(hud.scrub_capsule, false, 120, motion.scrub());
    assert(menu.opacity == 0 && drawer.opacity == 0);
    assert(timeline.track.bottom - timeline.track.top == 5);
}
