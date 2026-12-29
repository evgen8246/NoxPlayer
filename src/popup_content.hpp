#pragma once

#include "playback_format.hpp"
#include "playback_state.hpp"

enum class ActivePopupMenu : uint8_t {
    None = 0,
    Speed,
    AudioSubtitles,
    Upscaler
};

enum class PopupAction { Speed, Audio, Subtitles, AddSubtitle, Upscaler, Quality };

// Consume labels synchronously so opening a menu needs no copy of the track list.
template<class Header, class Row, class Divider>
void visit_popup_content(ActivePopupMenu menu, const PlaybackState& state, int upscaler,
                         Header header, Row row, Divider divider) {
    if (menu == ActivePopupMenu::None) return;
    if (menu == ActivePopupMenu::Speed) {
        header(L"Скорость");
        for (double sp : kSpeedPresets) {
            const bool active = std::abs(state.speed - sp) < 0.01;
            row(PopupAction::Speed, sp, 0, format_speed_menu_label(sp), L"", active);
        }
    } else if (menu == ActivePopupMenu::Upscaler) {
        header(L"Апскейлер (GPU)");
        for (const auto& preset : kUpscalerPresets) {
            const bool active = (upscaler == preset.id);
            row(PopupAction::Upscaler, 0, preset.id, preset.label, L"", active);
        }
    } else {
        if (!state.qualities.empty()) {
            header(L"Качество");
            for (size_t i = 0; i < state.qualities.size(); ++i) {
                const auto& option = state.qualities[i];
                row(PopupAction::Quality, 0, static_cast<int64_t>(i), option.label, L"",
                         option.selected);
            }
            divider();
        }
        header(L"Аудио");
        for (const auto& tr : state.audio_tracks) {
            row(PopupAction::Audio, 0, tr.id, tr.title, tr.channels, tr.selected);
        }
        divider();

        header(L"Субтитры");
        bool any_sub_selected = false;
        for (const auto& s : state.sub_tracks) {
            if (s.selected) any_sub_selected = true;
        }
        row(PopupAction::Subtitles, 0, 0, L"Выкл.", L"", !any_sub_selected);
        for (const auto& tr : state.sub_tracks) {
            row(PopupAction::Subtitles, 0, tr.id, tr.title, L"", tr.selected);
        }
        row(PopupAction::AddSubtitle, 0, 0, L"Добавить файл…", L"", false);
    }
}
