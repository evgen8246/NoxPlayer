#ifdef NDEBUG
#undef NDEBUG
#endif
#include "popup_layout.hpp"
#include <cassert>

struct Entry {
    PopupAction action;
    double speed;
    int64_t id;
    std::wstring label, hint;
    bool checked;
};

int main() {
    PlaybackState state;
    std::vector<Entry> rows;
    int headers, dividers;
    auto collect = [&](ActivePopupMenu menu) {
        rows.clear();
        headers = dividers = 0;
        visit_popup_content(menu, state, 1, [&](const wchar_t*) { ++headers; },
            [&](PopupAction action, double speed, int64_t id, const std::wstring& label,
                const std::wstring& hint, bool checked) {
                rows.push_back({action, speed, id, label, hint, checked});
            }, [&] { ++dividers; });
    };
    collect(ActivePopupMenu::None);
    assert(rows.empty() && !headers && !dividers);
    collect(ActivePopupMenu::AudioSubtitles);
    assert(headers == 2 && dividers == 1 && rows.size() == 2);
    assert(rows[0].action == PopupAction::Subtitles && rows[0].checked && !rows[0].id);
    assert(rows[1].action == PopupAction::AddSubtitle);
    state.qualities.resize(2);
    state.qualities[1].selected = true;
    state.audio_tracks.push_back({7, L"audio", L"Original", L"", L"5.1", true});
    state.sub_tracks.push_back({23, L"sub", L"English", L"", L"", true});
    collect(ActivePopupMenu::AudioSubtitles);
    assert(headers == 3 && dividers == 2 && rows.size() == 6);
    assert(rows[1].action == PopupAction::Quality && rows[1].id == 1 && rows[1].checked);
    assert(rows[2].action == PopupAction::Audio && rows[2].id == 7 && rows[2].hint == L"5.1");
    assert(!rows[3].checked && rows[4].checked && rows[4].id == 23);
    assert(rows.back().action == PopupAction::AddSubtitle);
    state.speed = 1.25;
    collect(ActivePopupMenu::Speed);
    assert(rows.size() == kSpeedPresets.size());
    for (const auto& row : rows) assert(row.checked == (row.speed == 1.25));
    collect(ActivePopupMenu::Upscaler);
    assert(rows.size() == kUpscalerPresets.size());
    for (const auto& row : rows) assert(row.checked == (row.id == 1));

    const auto hud = compute_hud_layout({960, 720});
    const auto speed = compute_popup_layout(hud, 960, false, ActivePopupMenu::Speed, state, 1, 100);
    assert(speed.panel.bottom - speed.panel.top == 244 && speed.scroll == 0);
    assert(speed.panel.bottom == hud.ctl_capsule.top - 8 && speed.panel.right <= 948);
    const auto mini = compute_hud_layout({480, 320, true});
    const auto compact = compute_popup_layout(mini, 480, true, ActivePopupMenu::Speed, state, 0.5f, -1);
    assert(compact.compact && compact.panel.right - compact.panel.left == 128 && compact.scroll == 0);
    assert(compact.panel.top >= 10 && compact.row_height == 26);
    const auto partial = compact.hit_bounds(compact.row_at(compact.clip.top - 10));
    assert(partial && partial->top == compact.transform.map(compact.clip).top);
    assert(!compact.hit_bounds(compact.row_at(compact.clip.bottom)));

    state.audio_tracks.resize(50);
    const auto tracks = compute_popup_layout(hud, 960, false, ActivePopupMenu::AudioSubtitles, state, 1, 9999);
    assert(tracks.panel.top == 32 && tracks.panel.bottom == hud.ctl_capsule.top - 8);
    const auto tall = compute_popup_layout(compute_hud_layout({960, 900}), 960, false,
                                           ActivePopupMenu::AudioSubtitles, state, 1, 0);
    assert(tall.panel.bottom - tall.panel.top == 560);
    const float content = 3 * 28 + 2 * 13 + (50 + 1 + 2 + 2) * 34;
    assert(tracks.scroll == content - (tracks.clip.bottom - tracks.clip.top));
    // A stationary pointer selects the row currently under it, including after a scroll.
    PopupLines lines;
    const auto update_tracks = [&](float scroll) {
        const auto layout = compute_popup_layout(hud, 960, false, ActivePopupMenu::AudioSubtitles, state, 1, scroll);
        lines.update(layout, ActivePopupMenu::AudioSubtitles, state, 0);
    };
    const float x = tracks.clip.left + 20;
    const float y = tracks.clip.top + tracks.header_height + tracks.row_height * 0.5f;
    update_tracks(0);
    assert(!lines.at(x, tracks.clip.top + 5));
    assert(lines.at(x, y) && lines.at(x, y)->command.action == PopupAction::Quality);
    assert(lines.at(x, y)->command.track_id == 0 && !lines.at(x, y)->checked);
    update_tracks(48);
    assert(lines.at(x, y) && lines.at(x, y)->command.track_id == 1 && lines.at(x, y)->checked);
    update_tracks(68);
    assert(!lines.at(x, y)); // Audio heading.
    update_tracks(9999);
    const auto* last = lines.at(x, tracks.clip.bottom - 5);
    assert(last && last->command.action == PopupAction::AddSubtitle);
    assert(!lines.at(x, tracks.clip.bottom + 1));
    assert(lines.visible().size() < state.audio_tracks.size());

    lines.update(compact, ActivePopupMenu::Speed, state, 0);
    const auto first = compact.transform.map(compact.row_at(compact.clip.top + compact.header_height));
    const auto* option = lines.at(first.left + 1, first.top + 1);
    assert(option && option->command.action == PopupAction::Speed && option->command.speed == kSpeedPresets.front());
    lines.update({}, ActivePopupMenu::None, state, 0);
    assert(lines.visible().empty() && !lines.at(first.left + 1, first.top + 1));
    assert(compute_popup_layout(hud, 960, false, ActivePopupMenu::None, state, 1, 0).opacity == 0);
    assert(compute_popup_layout({}, 960, false, ActivePopupMenu::Speed, state, 1, 0).opacity == 0);
}
