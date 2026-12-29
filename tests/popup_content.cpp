#ifdef NDEBUG
#undef NDEBUG
#endif
#include "popup_content.hpp"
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
}
