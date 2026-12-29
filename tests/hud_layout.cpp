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
    const auto drawer = compute_playlist_layout(960, 600, 500, 1, 50, 34);
    assert(drawer.panel.right == 948 && drawer.panel.bottom <= 488);
    assert((drawer.target_at(drawer.clip.left, drawer.clip.top) == HudTarget{HudButton::Row, 1}));
    assert(drawer.target_at(drawer.clip.left, drawer.clip.bottom).button == HudButton::None);
    assert(drawer.target_at(drawer.add.right, drawer.add.top).button == HudButton::Add);
    assert(drawer.target_at(drawer.clear.left, drawer.clear.top).button == HudButton::Clear);
    assert(compute_playlist_layout(960, 600, 0, 0, 50, 0).target_at(0, 0).button == HudButton::None);
    const PopupTransform opening{0.9f, 100, 200, 5};
    const auto row = opening.map({0, 100, 100, 200});
    assert(row.left == 10 && row.top == 115 && row.right == 100 && row.bottom == 205);

    assert(compute_home_layout(800, 80, 66).scale == 0);
    const auto compact = compute_home_layout(800, 500, 66);
    assert(compact.cards[0].frame.left == 40 && compact.cards[0].frame.top == 152);
    assert(compact.cards[3].frame.right == 760 && compact.drop.bottom == 470);
    const auto& last = compact.cards[3].bounds;
    assert(home_target_at(compact, 3, last.left, last.top).button == HudButton::None);
    assert((home_target_at(compact, 10, last.left, last.top) == HudTarget{HudButton::Card, 3}));
    assert(home_target_at(compact, 0, compact.file.left, compact.file.top).button == HudButton::File);
    const auto normal = compute_hud_layout({960, 600});
    assert(top_button_at(normal, normal.settings_btn.left, normal.settings_btn.top) == HudButton::Url);
    assert(top_button_at(normal, normal.settings_btn.left + 1, normal.settings_btn.top) == HudButton::Settings);
    assert(playback_button_at(normal, normal.play_capsule.left, normal.play_capsule.top) == HudButton::Play);
    const auto pipLayout = compute_hud_layout({480, 320, true});
    assert(top_button_at(pipLayout, 0, 0) == HudButton::None);
    assert(playback_button_at(pipLayout, pipLayout.pip_close_btn.right, pipLayout.pip_close_btn.top) == HudButton::ClosePip);
    assert(playback_button_at(pipLayout, 0, 0) == HudButton::None);
    for (float w : {480.f, 800.f, 960.5f, 1280.f, 3840.f}) {
        for (float h : {320.f, 500.f, 600.5f, 720.f, 2160.f}) {
            const auto top = compute_hud_layout({w, h}).top_bar.bottom;
            const auto home = compute_home_layout(w, h, top);
            assert(home.heading.top > top && home.heading.right < home.url.left);
            assert(home.url.right < home.file.left && inside(home.file, w, h));
            assert(inside(home.drop, w, h) && !empty(home.drop));
            float previous = 0;
            for (const auto& card : home.cards) {
                assert(card.bounds.left > previous && card.bounds.top > home.file.bottom);
                assert(card.bounds.bottom < home.drop.top && inside(card.bounds, w, h));
                for (const auto& r : {card.frame, card.progress, card.title, card.remaining}) {
                    assert(!empty(r) && r.left >= card.bounds.left && r.right <= card.bounds.right);
                    assert(r.top >= card.bounds.top && r.bottom <= card.bounds.bottom);
                }
                previous = card.bounds.right;
            }
        }
    }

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
