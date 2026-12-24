#include "overlay_window.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "playback_format.hpp"

void OverlayWindow::draw_popup_menus(float dip_w, float /*dip_h*/) {
    popup_rows_.clear();
    if (active_popup_ == ActivePopupMenu::None || popup_anim_progress_ <= 0.01f) return;

    const bool is_speed = (active_popup_ == ActivePopupMenu::Speed);
    const bool is_upscaler = (active_popup_ == ActivePopupMenu::Upscaler);
    const bool is_compact_list = is_speed || is_upscaler;
    const bool compact = is_speed && pip_;
    const float row_h = compact ? 26.0f : 34.0f;
    const float hdr_h = compact ? 22.0f : 28.0f;
    const float mw = compact ? 128.0f : (is_compact_list ? kSpeedMenuWidth : kAvMenuWidth);

    const float bottom = hud_.ctl_capsule.top - 8.0f;
    const int av_rows = static_cast<int>(state_.audio_tracks.size()) +
                        static_cast<int>(state_.sub_tracks.size()) + 2;
    // Heading, rows and divider of the quality section.
    const float quality_h = state_.qualities.empty() ? 0.0f
        : 28.0f + static_cast<float>(state_.qualities.size()) * 34.0f + 13.0f;
    const float available_height = bottom - (pip_ ? 10.0f : 32.0f);
    if (available_height <= 0.0f) return;
    const size_t list_count = is_upscaler ? kUpscalerPresets.size() : kSpeedPresets.size();
    const float list_content_h = 12.0f + hdr_h + list_count * row_h;
    const float av_content_height = 12.0f + quality_h + 28.0f * 2.0f + 13.0f + av_rows * 34.0f;
    const float desired_height = is_compact_list
        ? (compact ? list_content_h : (is_upscaler ? list_content_h : kSpeedMenuHeight))
        : std::clamp(av_content_height, 180.0f, 560.0f);
    const float mh = std::min(desired_height, available_height);

    const D2D1_RECT_F& btn_rect = is_speed ? hud_.speed_chip : (is_upscaler ? hud_.ai_btn : hud_.av_btn);
    const float anchor_cx = (btn_rect.left + btn_rect.right) * 0.5f;
    const float left = std::clamp(anchor_cx - mw * 0.5f, 12.0f, std::max(12.0f, dip_w - mw - 12.0f));
    const float top = bottom - mh;

    const float t = std::clamp(popup_anim_progress_, 0.0f, 1.0f);
    const float scale = 0.88f + 0.12f * t;
    const float pivot_x = left + mw * (is_speed ? 0.78f : 0.86f);
    const float pivot_y = bottom;

    D2D1::Matrix3x2F old_transform;
    d2d_context_->GetTransform(&old_transform);
    const D2D1::Matrix3x2F m =
        D2D1::Matrix3x2F::Translation(-pivot_x, -pivot_y) *
        D2D1::Matrix3x2F::Scale(scale, scale) *
        D2D1::Matrix3x2F::Translation(pivot_x, pivot_y + (1.0f - t) * 10.0f);
    d2d_context_->SetTransform(m * old_transform);

    popup_rect_ = D2D1::RectF(left, top, left + mw, bottom);
    if (pip_) {
        draw_themed_glass(popup_rect_, kMenuRadius, hud_glass(), t);
    } else {
        draw_themed_glass(popup_rect_, kMenuRadius, design_theme::hud_menu, t);
    }

    const float clip_top = top + 6.0f;
    const float clip_bottom = bottom - 6.0f;
    const float content_h = is_compact_list ? (hdr_h + list_count * row_h) : (av_content_height - 12.0f);
    const float max_scroll = std::max(0.0f, content_h - (clip_bottom - clip_top));
    popup_scroll_y_ = std::clamp(popup_scroll_y_, 0.0f, max_scroll);

    const D2D1_RECT_F clip_rc{left + 4.0f, clip_top, left + mw - 4.0f, clip_bottom};
    d2d_context_->PushAxisAlignedClip(clip_rc, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    float y = clip_top - popup_scroll_y_;
    auto draw_header = [&](const wchar_t* title) {
        if (y + hdr_h >= clip_top && y <= clip_bottom && title_format_ && text_muted_brush_) {
            const float pad_t = compact ? 3.0f : 6.0f;
            d2d_context_->DrawTextW(title, static_cast<UINT32>(wcslen(title)),
                                    title_format_.Get(),
                                    {left + 14.0f, y + pad_t, left + mw - 10.0f, y + hdr_h - 2.0f},
                                    text_muted_brush_.Get());
        }
        y += hdr_h;
    };

    auto draw_row = [&](PopupAction action, double speed, int64_t track_id,
                        const std::wstring& label, const std::wstring& right_hint, bool checked) {
        const D2D1_RECT_F row_rc{left + 6.0f, y, left + mw - 6.0f, y + row_h};
        y += row_h;
        if (row_rc.bottom < clip_top || row_rc.top > clip_bottom) return;

        const D2D1_RECT_F hit_rc{row_rc.left, std::max(row_rc.top, clip_top),
                                 row_rc.right, std::min(row_rc.bottom, clip_bottom)};
        const int hit_idx = static_cast<int>(popup_rows_.size());
        popup_rows_.push_back({action, speed, track_id, hit_rc});

        const float row_r = compact ? 9.0f : 12.0f;
        if (checked && glass_chip_active_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(row_rc, row_r, row_r), glass_chip_active_.Get());
        } else if (hit_idx == hovered_popup_row_ && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(row_rc, row_r, row_r), glass_hover_.Get());
        }

        if (checked && text_white_brush_) {
            const float cx = row_rc.left + 13.0f;
            const float cy = (row_rc.top + row_rc.bottom) * 0.5f;
            d2d_context_->DrawLine({cx - 4.0f, cy}, {cx - 1.0f, cy + 3.5f}, text_white_brush_.Get(), 2.0f);
            d2d_context_->DrawLine({cx - 1.0f, cy + 3.5f}, {cx + 5.0f, cy - 3.5f}, text_white_brush_.Get(), 2.0f);
        }

        if (text_format_ && text_white_brush_) {
            const float text_r = right_hint.empty() ? (row_rc.right - 8.0f) : (row_rc.right - 56.0f);
            const float pad_t = compact ? 3.0f : 7.0f;
            d2d_context_->DrawTextW(label.c_str(), static_cast<UINT32>(label.size()),
                                    text_format_.Get(),
                                    {row_rc.left + 26.0f, row_rc.top + pad_t, text_r, row_rc.bottom - 3.0f},
                                    text_white_brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        if (!right_hint.empty() && title_format_ && text_muted_brush_) {
            d2d_context_->DrawTextW(right_hint.c_str(), static_cast<UINT32>(right_hint.size()),
                                    title_format_.Get(),
                                    {row_rc.right - 54.0f, row_rc.top + 9.0f, row_rc.right - 10.0f, row_rc.bottom - 5.0f},
                                    text_muted_brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
    };

    if (is_speed) {
        draw_header(L"Скорость");
        for (double sp : kSpeedPresets) {
            const bool active = std::abs(state_.speed - sp) < 0.01;
            draw_row(PopupAction::Speed, sp, 0, format_speed_menu_label(sp), L"", active);
        }
    } else if (is_upscaler) {
        draw_header(L"Апскейлер (GPU)");
        for (const auto& preset : kUpscalerPresets) {
            const bool active = (upscaler_preset_ == preset.id);
            draw_row(PopupAction::Upscaler, 0, preset.id, preset.label, L"", active);
        }
    } else {
        if (!state_.qualities.empty()) {
            draw_header(L"Качество");
            for (size_t i = 0; i < state_.qualities.size(); ++i) {
                const auto& option = state_.qualities[i];
                draw_row(PopupAction::Quality, 0, static_cast<int64_t>(i), option.label, L"",
                         option.selected);
            }
            if (glass_divider_) {
                d2d_context_->FillRectangle({left + 16.0f, y + 6.0f, left + mw - 16.0f, y + 7.0f},
                                            glass_divider_.Get());
            }
            y += 13.0f;
        }
        draw_header(L"Аудио");
        for (const auto& tr : state_.audio_tracks) {
            draw_row(PopupAction::Audio, 0, tr.id, tr.title, tr.channels, tr.selected);
        }

        if (glass_divider_) {
            d2d_context_->FillRectangle({left + 16.0f, y + 6.0f, left + mw - 16.0f, y + 7.0f},
                                        glass_divider_.Get());
        }
        y += 13.0f;

        draw_header(L"Субтитры");
        bool any_sub_selected = false;
        for (const auto& s : state_.sub_tracks) {
            if (s.selected) any_sub_selected = true;
        }
        draw_row(PopupAction::Subtitles, 0, 0, L"Выкл.", L"", !any_sub_selected);
        for (const auto& tr : state_.sub_tracks) {
            draw_row(PopupAction::Subtitles, 0, tr.id, tr.title, L"", tr.selected);
        }
        draw_row(PopupAction::AddSubtitle, 0, 0, L"Добавить файл…", L"", false);
    }

    d2d_context_->PopAxisAlignedClip();
    d2d_context_->SetTransform(old_transform);
}

void OverlayWindow::draw_playlist_drawer(float dip_w, float dip_h) {
    playlist_viewport_ = {};
    if (playlist_anim_progress_ <= 0.01f) return;

    const float t = std::clamp(playlist_anim_progress_, 0.0f, 1.0f);
    const float pw = std::min(kPlaylistWidth, std::max(200.0f, dip_w - 24.0f));
    const float slide_offset = (1.0f - t) * (pw + 24.0f);
    const float left = dip_w - pw - 12.0f + slide_offset;
    const float top = 76.0f;
    const float max_bottom = (!home_ && hud_visible_ && hud_.ctl_capsule.top > 120.0f)
        ? (hud_.ctl_capsule.top - 12.0f)
        : (dip_h - 16.f);
    const float bottom = std::min(top + design_theme::playlist_height, max_bottom);

    playlist_panel_rect_ = D2D1::RectF(left, top, left + pw, bottom);
    draw_themed_glass(playlist_panel_rect_, kMenuRadius, design_theme::playlist, t);

    // Заголовок панели
    if (title_format_ && text_muted_brush_) {
        const std::wstring hdr = std::format(L"Плейлист ({})", playlist_.size());
        d2d_context_->DrawTextW(hdr.c_str(), static_cast<UINT32>(hdr.size()),
                                title_format_.Get(),
                                {left + 16.0f, top + 12.0f, left + pw - 16.0f, top + 30.0f},
                                text_muted_brush_.Get());
    }

    const float list_top = top + 38.0f;
    const float footer_h = 44.0f;
    const float list_bottom = bottom - footer_h - 6.0f;
    playlist_viewport_ = PlaylistViewport(list_top, list_bottom, playlist_.size(), playlist_scroll_y_);
    playlist_scroll_y_ = playlist_viewport_.scroll();
    const auto hovered = playlist_row_at(cursor_dip_.x, cursor_dip_.y);

    const D2D1_RECT_F clip_rc{left + 6.0f, list_top, left + pw - 6.0f, list_bottom};
    d2d_context_->PushAxisAlignedClip(clip_rc, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    for (size_t i = playlist_viewport_.first(); i < playlist_viewport_.end(); ++i) {
        const float ry = playlist_viewport_.row_top(i);
        const D2D1_RECT_F row_rc{clip_rc.left, ry, clip_rc.right, ry + PlaylistViewport::row_height};
        const bool is_cur = i == playlist_.current_index();
        if (is_cur && glass_chip_active_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(row_rc, 12.0f, 12.0f), glass_chip_active_.Get());
        } else if (hovered == i && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(row_rc, 12.0f, 12.0f), glass_hover_.Get());
        }

        if (text_format_ && text_white_brush_) {
            const std::wstring label = std::format(L"{}. {}", i + 1, playlist_.items()[i].title);
            d2d_context_->DrawTextW(label.c_str(), static_cast<UINT32>(label.size()),
                                    text_format_.Get(),
                                    {row_rc.left + 12.0f, row_rc.top + 7.0f, row_rc.right - 12.0f, row_rc.bottom - 5.0f},
                                    text_white_brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
    }

    d2d_context_->PopAxisAlignedClip();

    if (glass_divider_) {
        d2d_context_->FillRectangle({left + 14.0f, list_bottom + 2.0f, left + pw - 14.0f, list_bottom + 3.0f},
                                    glass_divider_.Get());
    }

    const float btn_y = bottom - footer_h + 4.0f;
    const float half_w = (pw - 24.0f) * 0.5f;
    playlist_add_btn_rect_ = D2D1::RectF(left + 8.0f, btn_y, left + 8.0f + half_w, bottom - 8.0f);
    playlist_clear_btn_rect_ = D2D1::RectF(playlist_add_btn_rect_.right + 8.0f, btn_y, left + pw - 8.0f, bottom - 8.0f);

    auto draw_footer_btn = [&](const D2D1_RECT_F& r, const wchar_t* lbl) {
        if (pt_in_rect(r, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(r, 12.0f, 12.0f), glass_hover_.Get());
        }
        if (badge_format_ && text_white_brush_) {
            d2d_context_->DrawTextW(lbl, static_cast<UINT32>(wcslen(lbl)),
                                    badge_format_.Get(), r, text_white_brush_.Get());
        }
    };
    draw_footer_btn(playlist_add_btn_rect_, L"+ Добавить");
    draw_footer_btn(playlist_clear_btn_rect_, L"Очистить");
}
