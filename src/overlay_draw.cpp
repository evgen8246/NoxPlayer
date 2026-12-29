#include "overlay_window.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "playback_format.hpp"

using Microsoft::WRL::ComPtr;

void OverlayWindow::layout_hud(float dip_w, float dip_h) {
    hud_ = compute_hud_layout({dip_w, dip_h, pip_, fullscreen_, maximized_});
    const float controls_top = !home_ && hud_visible_ ? hud_.ctl_capsule.top : 0.f;
    playlist_layout_ = compute_playlist_layout(dip_w, dip_h, controls_top, playlist_anim_progress_,
                                               playlist_.size(), playlist_scroll_y_);
    if (playlist_layout_.opacity > 0.f) playlist_scroll_y_ = playlist_layout_.viewport.scroll();
    popup_layout_ = compute_popup_layout(hud_, dip_w, pip_, active_popup_, state_,
                                         popup_anim_progress_, popup_scroll_y_);
    if (popup_layout_.opacity > 0.f) popup_scroll_y_ = popup_layout_.scroll;
    if (home_) home_layout_ = compute_home_layout(dip_w, dip_h, hud_.top_bar.bottom);
}

void OverlayWindow::draw_volume_popover() {
    if ((!vol_hovered_ && !vol_dragging_) || active_popup_ != ActivePopupMenu::None) return;
    if (hud_.vol_popover.right <= hud_.vol_popover.left) return;

    draw_themed_glass(hud_.vol_popover, (hud_.vol_popover.right - hud_.vol_popover.left) * 0.5f, hud_glass());

    const float t_left = hud_.vol_track.left;
    const float t_right = hud_.vol_track.right;
    const float t_top = hud_.vol_track.top;
    const float t_bottom = hud_.vol_track.bottom;
    const float cx = (t_left + t_right) * 0.5f;

    if (track_bg_brush_) {
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(hud_.vol_track, 2.0f, 2.0f), track_bg_brush_.Get());
    }

    const double vol_frac = state_.muted ? 0.0 : std::clamp(state_.volume / 150.0, 0.0, 1.0);
    const float fill_y = t_bottom - static_cast<float>(vol_frac) * (t_bottom - t_top);

    if (track_fg_brush_ && fill_y < t_bottom) {
        d2d_context_->FillRoundedRectangle(
            D2D1::RoundedRect({t_left, fill_y, t_right, t_bottom}, 2.0f, 2.0f),
            track_fg_brush_.Get());
    }
    if (thumb_fill_brush_) {
        const float r = pip_ ? 5.5f : 6.5f;
        d2d_context_->FillEllipse(D2D1::Ellipse({cx, fill_y}, r, r), thumb_fill_brush_.Get());
    }
}

void OverlayWindow::draw_button_hover(const D2D1_RECT_F& rect, float radius, bool light) {
    if (!pt_in_rect(rect, cursor_dip_.x, cursor_dip_.y)) return;

    using namespace D2D1;
    auto* dc = d2d_context_.Get();
    const auto shape = RoundedRect(rect, radius, radius);
    // A cool reflection stays visible on white buttons as well as on tinted glass.
    const D2D1_GRADIENT_STOP stops[] = {
        {0.f, ColorF(light ? 0xb4c9ff : 0xffffff, light ? .78f : .48f)},
        {.43f, ColorF(0xe7efff, .22f)},
        {1.f, ColorF(0xb4c9ff, 0.f)}
    };
    Microsoft::WRL::ComPtr<ID2D1GradientStopCollection> colors;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> reflection;
    if (SUCCEEDED(dc->CreateGradientStopCollection(stops, 3, &colors)) &&
        SUCCEEDED(dc->CreateLinearGradientBrush(
            LinearGradientBrushProperties(Point2F(rect.left, rect.top),
                Point2F(rect.left + (rect.right - rect.left) * .48f, rect.bottom)),
            colors.Get(), &reflection))) {
        dc->FillRoundedRectangle(shape, reflection.Get());
    }
}

void OverlayWindow::draw_top_bar() {
    if (home_) {
        draw_themed_glass(hud_.top_bar, fullscreen_ || maximized_ ? .5f : design_theme::top_radius,
                          design_theme::top_bar);
    } else {
        const D2D1_RECT_F buttons{
            std::max(hud_.top_bar.left, hud_.playlist_btn.left - 6.f),
            hud_.playlist_btn.top - 3.f,
            std::min(hud_.top_bar.right, hud_.win_buttons[2].right + 6.f),
            hud_.playlist_btn.bottom + 3.f
        };
        auto glass = design_theme::top_bar;
        glass.shine = 0.f;
        draw_themed_glass(buttons, design_theme::top_radius, glass);
    }
    if (!theme_brush_) return;
    theme_brush_->SetColor(D2D1::ColorF(0xf1f3ff));

    if (home_) {
        const float left = hud_.top_bar.left + 18.f;
        const float y = hud_.top_bar.top;
        if (!home_logo_) load_home_logo();
        if (home_logo_) d2d_context_->DrawBitmap(home_logo_.Get(), D2D1::RectF(left, y + 11, left + 28, y + 39));
        if (brand_format_) {
            const float title_x = left + (home_logo_ ? 42.f : 0.f);
            const D2D1_RECT_F label{title_x, y, std::max(title_x, hud_.playlist_btn.left), hud_.top_bar.bottom};
            d2d_context_->DrawTextW(L"NoxPlayer", 9, brand_format_.Get(), label, theme_brush_.Get(),
                                    D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
    }
    const auto center = [](const D2D1_RECT_F& r) {
        return D2D1::Point2F((r.left + r.right) * .5f, (r.top + r.bottom) * .5f);
    };
    const auto hover = [&](const D2D1_RECT_F& r) { draw_button_hover(r, 8.f); };
    if (playlist_open_ && glass_chip_active_) {
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(hud_.playlist_btn, 8.f, 8.f),
                                           glass_chip_active_.Get());
    }
    hover(hud_.playlist_btn);
    const auto list = center(hud_.playlist_btn);
    for (float dy : {-4.f, 0.f, 4.f})
        d2d_context_->DrawLine({list.x - 6.f, list.y + dy}, {list.x + 6.f, list.y + dy},
                               theme_brush_.Get(), 1.3f);
    hover(hud_.url_btn);
    if (badge_format_) {
        d2d_context_->DrawTextW(L"URL", 3, badge_format_.Get(), hud_.url_btn, theme_brush_.Get());
    }
    hover(hud_.settings_btn);
    const auto gear = center(hud_.settings_btn);
    d2d_context_->DrawEllipse(D2D1::Ellipse(gear, 3.6f, 3.6f), theme_brush_.Get(), 1.25f);
    for (int i = 0; i < 6; ++i) {
        const float angle = static_cast<float>(i) * (3.14159265f / 3.f);
        const float dx = std::cos(angle), dy = std::sin(angle);
        d2d_context_->DrawLine({gear.x + dx * 3.8f, gear.y + dy * 3.8f},
                               {gear.x + dx * 5.6f, gear.y + dy * 5.6f}, theme_brush_.Get(), 1.4f);
    }
    for (const auto& rect : hud_.win_buttons) hover(rect);
    const auto minimize = center(hud_.win_buttons[0]);
    d2d_context_->DrawLine({minimize.x - 9.f, minimize.y}, {minimize.x + 9.f, minimize.y}, theme_brush_.Get());
    const auto maximize = center(hud_.win_buttons[1]);
    d2d_context_->DrawRectangle({maximize.x - 4.f, maximize.y - 4.f, maximize.x + 4.f, maximize.y + 4.f},
                                theme_brush_.Get());
    const auto close = center(hud_.win_buttons[2]);
    d2d_context_->DrawLine({close.x - 4.f, close.y - 4.f}, {close.x + 4.f, close.y + 4.f}, theme_brush_.Get());
    d2d_context_->DrawLine({close.x + 4.f, close.y - 4.f}, {close.x - 4.f, close.y + 4.f}, theme_brush_.Get());
}

void OverlayWindow::draw_play_capsule() {
    const float radius = pip_ ? 19.0f : kCapsuleRadius;
    draw_themed_glass(hud_.play_capsule, radius, hud_glass());
    if (pt_in_rect(hud_.play_capsule, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
        const float inset = pip_ ? 4.0f : 6.0f;
        const D2D1_RECT_F inner{
            hud_.play_capsule.left + inset, hud_.play_capsule.top + inset,
            hud_.play_capsule.right - inset, hud_.play_capsule.bottom - inset
        };
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(inner, pip_ ? 15.0f : 26.0f, pip_ ? 15.0f : 26.0f), glass_hover_.Get());
    }

    const float cx = (hud_.play_capsule.left + hud_.play_capsule.right) * 0.5f;
    const float cy = (hud_.play_capsule.top + hud_.play_capsule.bottom) * 0.5f;
    const float s = pip_ ? 0.68f : 1.0f;
    if (!text_white_brush_) return;

    if (!state_.paused) {
        d2d_context_->FillRoundedRectangle(
            D2D1::RoundedRect({cx - 7.0f * s, cy - 8.5f * s, cx - 2.2f * s, cy + 8.5f * s}, 1.5f, 1.5f),
            text_white_brush_.Get());
        d2d_context_->FillRoundedRectangle(
            D2D1::RoundedRect({cx + 2.2f * s, cy - 8.5f * s, cx + 7.0f * s, cy + 8.5f * s}, 1.5f, 1.5f),
            text_white_brush_.Get());
    } else if (d2d_factory_) {
        ComPtr<ID2D1PathGeometry> tri;
        if (SUCCEEDED(d2d_factory_->CreatePathGeometry(&tri))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(tri->Open(&sink))) {
                sink->BeginFigure({cx - 5.5f * s, cy - 8.5f * s}, D2D1_FIGURE_BEGIN_FILLED);
                sink->AddLine({cx + 8.5f * s, cy});
                sink->AddLine({cx - 5.5f * s, cy + 8.5f * s});
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close();
                d2d_context_->FillGeometry(tri.Get(), text_white_brush_.Get());
            }
        }
    }
}

void OverlayWindow::draw_scrubber_capsule() {
    draw_themed_glass(hud_.scrub_capsule, pip_ ? 19.0f : kCapsuleRadius, hud_glass());

    const float t = std::clamp(scrub_thumb_expand_, 0.0f, 1.0f);
    const float track_h = pip_ ? (3.5f + 2.0f * t) : (5.0f + 3.0f * t);
    const float cy = (hud_.scrub_capsule.top + hud_.scrub_capsule.bottom) * 0.5f;
    const bool show_times = !pip_ && (hud_.scrub_capsule.right - hud_.scrub_capsule.left >= 210.0f);
    const float side = pip_ ? 14.0f : 20.0f;
    // Labels with hours, such as 1:23:45, need wider slots.
    const float hours = state_.duration >= 3600.0 ? 20.0f : 0.0f;
    const float left = hud_.scrub_capsule.left + (show_times ? 72.0f + hours : side);
    const float right = hud_.scrub_capsule.right - (show_times ? 78.0f + hours : side);
    if (right <= left) {
        track_rect_ = {};
        return;
    }

    const double frac = std::clamp(scrubbing_ ? scrub_fraction_ : state_.position_fraction(), 0.0, 1.0);
    const double cur_sec = scrubbing_ ? (frac * state_.duration) : state_.time_pos;

    if (show_times && dwrite_factory_ && hud_format_ && text_white_brush_) {
        const std::wstring elapsed = format_media_time(cur_sec);
        const std::wstring remain = format_remaining_time(cur_sec, state_.duration);
        const float el_left = hud_.scrub_capsule.left + 12.0f;
        const float el_w = std::max(1.0f, (left - 10.0f) - el_left);
        const float rm_left = right + 10.0f;
        const float rm_w = std::max(1.0f, (hud_.scrub_capsule.right - 12.0f) - rm_left);

        if (!elapsed_layout_ || elapsed_text_ != elapsed) {
            elapsed_text_ = elapsed;
            elapsed_layout_.Reset();
            dwrite_factory_->CreateTextLayout(
                elapsed_text_.c_str(), static_cast<UINT32>(elapsed_text_.size()),
                hud_format_.Get(), el_w, 20.0f, &elapsed_layout_);
        }
        if (!remain_layout_ || remain_text_ != remain) {
            remain_text_ = remain;
            remain_layout_.Reset();
            dwrite_factory_->CreateTextLayout(
                remain_text_.c_str(), static_cast<UINT32>(remain_text_.size()),
                hud_format_.Get(), rm_w, 20.0f, &remain_layout_);
        }
        if (elapsed_layout_) {
            d2d_context_->DrawTextLayout({el_left, cy - 10.0f}, elapsed_layout_.Get(), text_white_brush_.Get());
        }
        if (remain_layout_) {
            d2d_context_->DrawTextLayout({rm_left, cy - 10.0f}, remain_layout_.Get(), text_white_brush_.Get());
        }
    }

    track_rect_ = D2D1::RectF(left, cy - track_h * 0.5f, right, cy + track_h * 0.5f);
    const float split_x = left + static_cast<float>(frac) * (right - left);

    if (track_bg_brush_) {
        d2d_context_->FillRoundedRectangle(
            D2D1::RoundedRect(track_rect_, track_h * 0.5f, track_h * 0.5f),
            track_bg_brush_.Get());
    }
    if (track_cache_brush_ && state_.duration > 0.0) {
        const float cache_half_h = track_h * 0.32f;
        const auto time_x = [&](double seconds) {
            return left + static_cast<float>(std::clamp(seconds / state_.duration, 0.0, 1.0)) * (right - left);
        };
        for (const auto& range : state_.cache_ranges) {
            const float start = std::max(split_x, time_x(range.start));
            const float end = time_x(range.end);
            if (end <= start) continue;
            const float radius = std::min(cache_half_h, (end - start) * 0.5f);
            d2d_context_->FillRoundedRectangle(
                D2D1::RoundedRect({start, cy - cache_half_h, end, cy + cache_half_h}, radius, radius),
                track_cache_brush_.Get());
        }
    }
    if (track_fg_brush_ && split_x > left) {
        d2d_context_->FillRoundedRectangle(
            D2D1::RoundedRect({left, track_rect_.top, split_x, track_rect_.bottom},
                              track_h * 0.5f, track_h * 0.5f),
            track_fg_brush_.Get());
    }

    const float thumb_w = pip_ ? (11.0f + 7.0f * t) : (17.0f + (40.0f - 17.0f) * t);
    const float thumb_h = pip_ ? (11.0f + 5.0f * t) : (17.0f + (26.0f - 17.0f) * t);
    const float thumb_r = thumb_h * 0.5f;
    const float tx = std::clamp(split_x - thumb_w * 0.5f, left - thumb_w * 0.35f, right - thumb_w * 0.65f);
    const D2D1_RECT_F thumb = D2D1::RectF(tx, cy - thumb_h * 0.5f, tx + thumb_w, cy + thumb_h * 0.5f);

    if (t < 0.05f) {
        if (thumb_fill_brush_) {
            d2d_context_->FillRoundedRectangle(
                D2D1::RoundedRect(thumb, thumb_r, thumb_r),
                thumb_fill_brush_.Get());
        }
    } else {
        // The expanded thumb is clear glass on the capsule: no blur of its own.
        draw_glass_tint(thumb, thumb_r, design_theme::hud, 0.60f + 0.40f * t);
    }
}

void OverlayWindow::draw_controls_capsule() {
    draw_themed_glass(hud_.ctl_capsule, pip_ ? 19.0f : kCapsuleRadius, hud_glass());

    auto draw_ic_bg = [&](const D2D1_RECT_F& r, bool active) {
        const float rad = pip_ ? 16.0f : 26.0f;
        if (active && glass_chip_active_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), glass_chip_active_.Get());
        } else if (pt_in_rect(r, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(r, rad, rad), glass_hover_.Get());
        }
    };

    if (pip_) {
        const bool sp_on = (active_popup_ == ActivePopupMenu::Speed);
        ID2D1SolidColorBrush* chip_bg = sp_on ? glass_chip_active_.Get() : glass_hover_.Get();
        if (chip_bg) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(hud_.speed_chip, 14.0f, 14.0f), chip_bg);
        }
        draw_ic_bg(hud_.vol_btn, false);
        draw_ic_bg(hud_.fs_btn, false);
        if (badge_format_ && text_white_brush_) {
            const std::wstring sp_lbl = format_speed_chip(state_.speed);
            d2d_context_->DrawTextW(sp_lbl.c_str(), static_cast<UINT32>(sp_lbl.size()),
                                    badge_format_.Get(), hud_.speed_chip, text_white_brush_.Get());
            const wchar_t* vol_txt = state_.muted ? L"🔇" : L"🔊";
            d2d_context_->DrawTextW(vol_txt, static_cast<UINT32>(wcslen(vol_txt)),
                                    badge_format_.Get(), hud_.vol_btn, text_white_brush_.Get());
            const wchar_t* expand_txt = L"⤢";
            d2d_context_->DrawTextW(expand_txt, 1,
                                    badge_format_.Get(), hud_.fs_btn, text_white_brush_.Get());
        }
        return;
    }

    const bool sp_on = (active_popup_ == ActivePopupMenu::Speed);
    ID2D1SolidColorBrush* chip_bg = sp_on ? glass_chip_active_.Get() : glass_hover_.Get();
    if (chip_bg) {
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(hud_.speed_chip, 19.0f, 19.0f), chip_bg);
    }

    if (hud_format_ && text_white_brush_) {
        const std::wstring sp_lbl = format_speed_chip(state_.speed);
        d2d_context_->DrawTextW(sp_lbl.c_str(), static_cast<UINT32>(sp_lbl.size()),
                                hud_format_.Get(), hud_.speed_chip, text_white_brush_.Get());
    }

    draw_ic_bg(hud_.av_btn, active_popup_ == ActivePopupMenu::AudioSubtitles);
    draw_ic_bg(hud_.ai_btn, active_popup_ == ActivePopupMenu::Upscaler || upscaler_preset_ > 0);
    draw_ic_bg(hud_.vol_btn, false);
    draw_ic_bg(hud_.fs_btn, fullscreen_);

    if (hud_format_ && text_white_brush_) {
        d2d_context_->DrawTextW(L"CC", 2, hud_format_.Get(), hud_.av_btn, text_white_brush_.Get());
        d2d_context_->DrawTextW(L"AI", 2, hud_format_.Get(), hud_.ai_btn, text_white_brush_.Get());
        const wchar_t* vol_txt = state_.muted ? L"🔇" : L"🔊";
        d2d_context_->DrawTextW(vol_txt, static_cast<UINT32>(wcslen(vol_txt)),
                                hud_format_.Get(), hud_.vol_btn, text_white_brush_.Get());
        const wchar_t* fs_txt = fullscreen_ ? L"⤡" : L"⛶";
        d2d_context_->DrawTextW(fs_txt, static_cast<UINT32>(wcslen(fs_txt)),
                                hud_format_.Get(), hud_.fs_btn, text_white_brush_.Get());
    }
}

std::wstring OverlayWindow::chapter_title_at(double seconds) const {
    std::wstring result;
    for (const auto& ch : state_.chapters) {
        if (ch.time <= seconds) result = ch.title;
        else break;
    }
    return result;
}

void OverlayWindow::draw_timeline_tooltip(float dip_w) {
    if ((!progress_hovered_ && !scrubbing_) || state_.duration <= 0.0) return;

    const double frac = scrubbing_ ? scrub_fraction_ : hover_fraction_;
    const double sec = std::clamp(frac, 0.0, 1.0) * state_.duration;
    std::wstring label = format_media_time(sec);
    const std::wstring ch = chapter_title_at(sec);
    if (!ch.empty()) {
        label += L" · " + ch;
    }

    constexpr float text_h = 24.0f;
    if (dwrite_factory_ && (!hover_label_layout_ || hover_label_text_ != label)) {
        hover_label_text_ = label;
        hover_label_layout_.Reset();
        hover_label_width_ = 88.0f;
        IDWriteTextFormat* fmt = badge_format_ ? badge_format_.Get() : text_format_.Get();
        if (fmt && SUCCEEDED(dwrite_factory_->CreateTextLayout(
                hover_label_text_.c_str(), static_cast<UINT32>(hover_label_text_.size()),
                fmt, 340.0f, text_h, &hover_label_layout_))) {
            ComPtr<IDWriteInlineObject> ellipsis;
            dwrite_factory_->CreateEllipsisTrimmingSign(fmt, &ellipsis);
            DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            hover_label_layout_->SetTrimming(&trimming, ellipsis.Get());

            DWRITE_TEXT_METRICS m{};
            if (SUCCEEDED(hover_label_layout_->GetMetrics(&m))) {
                hover_label_width_ = std::clamp(m.width + 16.0f, 68.0f, 340.0f);
                // The text is centred in its layout box, so the box has to fit the card.
                hover_label_layout_->SetMaxWidth(hover_label_width_);
            }
        }
    }
    const float text_w = hover_label_width_;
    IDWriteTextLayout* layout = hover_label_layout_.Get();

    float card_w = text_w;
    float card_h = text_h + 6.0f;
    float img_w = 0.0f;
    float img_h = 0.0f;

    if (preview_bitmap_) {
        const float aspect = std::clamp(preview_aspect_, 0.4f, 2.5f);
        img_w = 192.0f;
        img_h = std::clamp(img_w / aspect, 76.0f, 160.0f);
        card_w = std::max(card_w, img_w + 12.0f);
        card_h = img_h + text_h + 16.0f;
    }

    const float anchor_x = scrubbing_
        ? (track_rect_.left + static_cast<float>(scrub_fraction_) * (track_rect_.right - track_rect_.left))
        : hover_x_dip_;
    const float left = std::clamp(anchor_x - card_w * 0.5f, 12.0f, std::max(12.0f, dip_w - card_w - 12.0f));
    const float bottom = hud_.scrub_capsule.top - 12.0f;
    const float top = bottom - card_h;

    draw_themed_glass({left, top, left + card_w, bottom}, 14.0f, design_theme::hint);

    if (preview_bitmap_) {
        const float ix = left + (card_w - img_w) * 0.5f;
        const float iy = top + 6.0f;
        d2d_context_->DrawBitmap(preview_bitmap_.Get(), {ix, iy, ix + img_w, iy + img_h});
    }

    if (layout && text_white_brush_) {
        const float tx = left + (card_w - text_w) * 0.5f;
        const float ty = bottom - text_h - 3.0f;
        d2d_context_->DrawTextLayout({tx, ty}, layout, text_white_brush_.Get());
    }
}

void OverlayWindow::draw_button_tooltip(float dip_w, float dip_h) {
    if (!d2d_context_ || !dwrite_factory_ || !badge_format_ || !text_white_brush_ || scrubbing_ || dialog_) return;

    enum class Area { Top, Controls, Playlist };
    struct Tip {
        D2D1_RECT_F rect;
        const wchar_t* text;
        Area area;
    };

    const Tip tips[] = {
        {hud_.playlist_btn,       L"Плейлист (P)",                                     Area::Top},
        {hud_.settings_btn,       L"Настройки",                                        Area::Top},
        {hud_.url_btn,            L"Открыть URL",                                      Area::Top},
        {hud_.win_buttons[0],        L"Свернуть",                                         Area::Top},
        {hud_.win_buttons[1],        maximized_ ? L"Восстановить" : L"Развернуть",  Area::Top},
        {hud_.win_buttons[2],        L"Закрыть",                                          Area::Top},
        {hud_.play_capsule,       state_.paused ? L"Воспроизвести (Пробел)" : L"Пауза (Пробел)", Area::Controls},
        {hud_.speed_chip,         L"Скорость воспроизведения",                         Area::Controls},
        {hud_.av_btn,             L"Аудио и субтитры",                                 Area::Controls},
        {hud_.ai_btn,             L"Апскейлер (GPU)",                                  Area::Controls},
        {hud_.vol_btn,            state_.muted ? L"Включить звук (M)" : L"Выключить звук (M)", Area::Controls},
        {hud_.fs_btn,             pip_ ? L"Развернуть плеер" : (fullscreen_ ? L"Обычный режим (F)" : L"Во весь экран (F)"), Area::Controls},
        {hud_.pip_close_btn,      L"Закрыть мини-окно",                                Area::Top},
        {playlist_layout_.add,   L"Добавить файлы (Ctrl+Shift+O)",                    Area::Playlist},
        {playlist_layout_.clear, L"Очистить плейлист",                                Area::Playlist},
    };

    const Tip* active = nullptr;
    for (const auto& tip : tips) {
        if (tip.area == Area::Playlist ? !playlist_open_ : !hud_visible_) continue;
        if (tip.area == Area::Controls && active_popup_ != ActivePopupMenu::None) continue;
        if (pt_in_rect(tip.rect, cursor_dip_.x, cursor_dip_.y)) {
            active = &tip;
            break;
        }
    }
    if (!active) return;

    if (!tooltip_layout_ || tooltip_text_ != active->text) {
        tooltip_text_ = active->text;
        tooltip_layout_.Reset();
        tooltip_width_ = 0.0f;
        const UINT32 len = static_cast<UINT32>(wcslen(active->text));
        if (FAILED(dwrite_factory_->CreateTextLayout(
                active->text, len, badge_format_.Get(), 400.0f, 24.0f, &tooltip_layout_)) || !tooltip_layout_) {
            return;
        }
        tooltip_layout_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        DWRITE_TEXT_METRICS metrics{};
        tooltip_layout_->GetMetrics(&metrics);
        tooltip_width_ = std::ceil(metrics.widthIncludingTrailingWhitespace);
    }

    const float pad_x = 10.0f;
    const float w = tooltip_width_ + pad_x * 2.0f;
    const float h = 24.0f;
    const float center_x = (active->rect.left + active->rect.right) * 0.5f;
    const float left = std::clamp(center_x - w * 0.5f, 8.0f, std::max(8.0f, dip_w - w - 8.0f));
    const float top = active->area == Area::Top
        ? std::min(dip_h - h - 8.0f, active->rect.bottom + 6.0f)
        : std::max(8.0f, active->rect.top - h - 6.0f);
    const D2D1_RECT_F card{left, top, left + w, top + h};

    draw_themed_glass(card, 8.0f, design_theme::hint);
    d2d_context_->DrawTextLayout({left + pad_x, top}, tooltip_layout_.Get(), text_white_brush_.Get(),
                                 D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void OverlayWindow::draw_osd(float dip_w) {
    if (!osd_visible_ || osd_text_.empty() || !osd_format_ || !text_white_brush_) return;
    const float w = std::clamp(static_cast<float>(osd_text_.size()) * 11.0f + 36.0f, 120.0f, 420.0f);
    const D2D1_RECT_F r{(dip_w - w) * 0.5f, 48.0f, (dip_w + w) * 0.5f, 88.0f};
    draw_themed_glass(r, 20.0f, design_theme::hint);
    d2d_context_->DrawTextW(osd_text_.c_str(), static_cast<UINT32>(osd_text_.size()),
                            osd_format_.Get(), r, text_white_brush_.Get());
}

// Resizing the capture waits for another process, and Windows delivers paint
// messages during that wait. A nested frame would deadlock on the capture.
void OverlayWindow::render() {
    if (!hwnd_ || !owner_hwnd_ || IsIconic(owner_hwnd_) || !frame_.begin()) return;
    render_frame();
    if (frame_.finish() && hwnd_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void OverlayWindow::render_frame() {
    if (const float dpi = frame_.take_dpi(); dpi > 0) apply_dpi(dpi);
    // DPI changes may have delivered another WM_SIZE during capture shutdown.
    const auto geometry = frame_.take_size();
    if (geometry.width) resize_swap_chain(geometry.width, geometry.height);
    if (!ensure_device_resources()) return;
    const bool backdrop_ready = update_backdrop();
    if (frame_.geometry_changed() || !hwnd_ || IsIconic(owner_hwnd_)) return;

    const float dip_w = static_cast<float>(pixel_w_) * 96.0f / dpi_;
    const float dip_h = static_cast<float>(pixel_h_) * 96.0f / dpi_;
    layout_hud(dip_w, dip_h);
    if (!ensure_glass_resources() || !backdrop_ready) return;
    ensure_glass_brushes();
    // Only here, so nothing moves while the first captured frame is awaited.
    step_animation();

    d2d_context_->BeginDraw();
    d2d_context_->SetTarget(scene_.Get());
    d2d_context_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));

    if (home_) {
        draw_home(dip_w, dip_h);
        draw_top_bar();
        draw_playlist_drawer();
    } else if (hud_visible_) {
        if (!pip_) {
            draw_top_bar();
        } else {
            draw_themed_glass(hud_.pip_close_btn, 14.0f, design_theme::hud);
            if (pt_in_rect(hud_.pip_close_btn, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
                d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(hud_.pip_close_btn, 14.0f, 14.0f), glass_hover_.Get());
            }
            if (text_white_brush_) {
                const float cx = (hud_.pip_close_btn.left + hud_.pip_close_btn.right) * 0.5f;
                const float cy = (hud_.pip_close_btn.top + hud_.pip_close_btn.bottom) * 0.5f;
                d2d_context_->DrawLine({cx - 4.5f, cy - 4.5f}, {cx + 4.5f, cy + 4.5f}, text_white_brush_.Get(), 1.5f);
                d2d_context_->DrawLine({cx + 4.5f, cy - 4.5f}, {cx - 4.5f, cy + 4.5f}, text_white_brush_.Get(), 1.5f);
            }
        }
        draw_play_capsule();
        draw_scrubber_capsule();
        draw_controls_capsule();
        draw_volume_popover();
        draw_timeline_tooltip(dip_w);
        draw_popup_menus();
        draw_playlist_drawer();
        draw_button_tooltip(dip_w, dip_h);
    }
    draw_osd(dip_w);
    if (dialog_) draw_glass_shadow(dialog_rect(), design_theme::dialog_radius, dialog_glass_, 1.f);

    d2d_context_->SetTarget(target_bitmap_.Get());
    d2d_context_->DrawImage(scene_.Get(), D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                            D2D1_COMPOSITE_MODE_SOURCE_COPY);
    if (FAILED(d2d_context_->EndDraw())) {
        release_device_resources();
        return;
    }
    if (FAILED(swap_chain_->Present(1, 0))) {
        release_device_resources();
        return;
    }
    if (animating_) InvalidateRect(hwnd_, nullptr, FALSE);
    if (dialog_ && on_dialog_backdrop) on_dialog_backdrop();
}
