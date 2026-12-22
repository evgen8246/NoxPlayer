#include "overlay_window.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "playback_format.hpp"

using Microsoft::WRL::ComPtr;

void OverlayWindow::draw_glass_surface(const D2D1_RECT_F& rect, float radius,
                                       bool is_menu, float alpha) {
    if (!d2d_context_ || alpha <= 0.001f) return;
    ensure_glass_brushes();

    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(rect, radius, radius);
    ID2D1SolidColorBrush* base = is_menu ? glass_menu_base_.Get() : glass_capsule_base_.Get();
    if (base) {
        const float prev_a = base->GetOpacity();
        base->SetOpacity(prev_a * alpha);
        d2d_context_->FillRoundedRectangle(rr, base);
        base->SetOpacity(prev_a);
    }

    if (glass_rim_brush_) {
        const float prev_a = glass_rim_brush_->GetOpacity();
        glass_rim_brush_->SetOpacity(prev_a * alpha);
        const D2D1_ROUNDED_RECT inner = D2D1::RoundedRect(
            D2D1::RectF(rect.left + 0.5f, rect.top + 0.5f, rect.right - 0.5f, rect.bottom - 0.5f),
            std::max(1.0f, radius - 0.5f),
            std::max(1.0f, radius - 0.5f)
        );
        d2d_context_->DrawRoundedRectangle(inner, glass_rim_brush_.Get(), 1.0f);
        glass_rim_brush_->SetOpacity(prev_a);
    }
}

void OverlayWindow::layout_hud_geometry(float dip_w, float dip_h) {
    top_bar_rect_ = D2D1::RectF(0.0f, 0.0f, dip_w, 28.0f);
    top_controls_rect_ = D2D1::RectF(dip_w - 8.0f - 90.0f, 3.0f, dip_w - 8.0f, 25.0f);
    top_actions_rect_ = D2D1::RectF(top_controls_rect_.left - 8.0f - 90.0f, 3.0f,
                                    top_controls_rect_.left - 8.0f, 25.0f);
    settings_btn_rect_ = D2D1::RectF(top_actions_rect_.left, 3.0f, top_actions_rect_.left + 30.0f, 25.0f);
    url_btn_rect_ = D2D1::RectF(top_actions_rect_.left + 30.0f, 3.0f, top_actions_rect_.left + 60.0f, 25.0f);
    playlist_btn_rect_ = D2D1::RectF(top_actions_rect_.left + 60.0f, 3.0f, top_actions_rect_.right, 25.0f);
    for (int i = 0; i < 3; ++i) {
        const float l = top_controls_rect_.left + i * 30.0f;
        win_btn_rects_[i] = D2D1::RectF(l, top_controls_rect_.top, l + 30.0f, top_controls_rect_.bottom);
    }

    const float bottom = dip_h - kBottomMargin;
    const float top = bottom - kCapsuleHeight;
    const float ctl_w = 258.0f;
    const float max_pad = std::clamp(
        (dip_w - kCapsuleHeight - ctl_w - 2.0f * kCapsuleGap - 100.0f) * 0.5f,
        12.0f, 160.0f
    );
    float side_pad = std::clamp(dip_w * 0.125f, 12.0f, max_pad);
    if (fullscreen_) {
        const float normal_scrub_w = dip_w - 2.0f * side_pad - kCapsuleHeight - ctl_w - 2.0f * kCapsuleGap;
        const float shrunk_scrub_w = std::max(140.0f, normal_scrub_w * 0.70f);
        side_pad += (normal_scrub_w - shrunk_scrub_w) * 0.5f;
    }

    play_capsule_rect_ = D2D1::RectF(side_pad, top, side_pad + kCapsuleHeight, bottom);
    ctl_capsule_rect_ = D2D1::RectF(dip_w - side_pad - ctl_w, top, dip_w - side_pad, bottom);
    scrub_capsule_rect_ = D2D1::RectF(
        play_capsule_rect_.right + kCapsuleGap,
        top,
        ctl_capsule_rect_.left - kCapsuleGap,
        bottom
    );

    float x = ctl_capsule_rect_.left + 8.0f;
    const float cy = (top + bottom) * 0.5f;
    speed_chip_rect_ = D2D1::RectF(x, cy - 19.0f, x + speed_chip_width_, cy + 19.0f);
    x = speed_chip_rect_.right + 4.0f;

    auto make_ic = [&](D2D1_RECT_F& r) {
        r = D2D1::RectF(x, cy - 26.0f, x + 52.0f, cy + 26.0f);
        x += 56.0f;
    };
    make_ic(av_btn_rect_);
    make_ic(vol_btn_rect_);
    make_ic(fs_btn_rect_);
}

void OverlayWindow::draw_top_bar(float dip_w) {
    if (top_shade_brush_) {
        d2d_context_->FillRectangle(top_bar_rect_, top_shade_brush_.Get());
    }
    if (!home && title_format_ && text_white_brush_ && !state_.media_title.empty()) {
        const D2D1_RECT_F tr = D2D1::RectF(12.0f, 4.0f, settings_btn_rect_.left - 12.0f, 24.0f);
        d2d_context_->DrawTextW(state_.media_title.c_str(), static_cast<UINT32>(state_.media_title.size()),
                                title_format_.Get(), tr, text_white_brush_.Get(),
                                D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    // Компактная капсула действий: Настройки / URL / Плейлист
    draw_glass_surface(top_actions_rect_, 11.0f, false, 1.0f);
    if (text_white_brush_) {
        // 1. Настройки (иконка шестерёнки)
        if (pt_in_rect(settings_btn_rect_, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(settings_btn_rect_, 11.0f, 11.0f), glass_hover_.Get());
        }
        {
            const float cx = (settings_btn_rect_.left + settings_btn_rect_.right) * 0.5f;
            const float cy = (settings_btn_rect_.top + settings_btn_rect_.bottom) * 0.5f;
            d2d_context_->DrawEllipse(D2D1::Ellipse({cx, cy}, 3.6f, 3.6f), text_white_brush_.Get(), 1.25f);
            for (int t = 0; t < 6; ++t) {
                const float angle = t * (3.14159265f / 3.0f);
                const float dx = std::cos(angle);
                const float dy = std::sin(angle);
                d2d_context_->DrawLine(
                    {cx + dx * 3.8f, cy + dy * 3.8f},
                    {cx + dx * 5.6f, cy + dy * 5.6f},
                    text_white_brush_.Get(), 1.4f
                );
            }
        }

        // 2. URL (иконка ссылки)
        if (pt_in_rect(url_btn_rect_, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(url_btn_rect_, 11.0f, 11.0f), glass_hover_.Get());
        }
        {
            const float cx = (url_btn_rect_.left + url_btn_rect_.right) * 0.5f;
            const float cy = (url_btn_rect_.top + url_btn_rect_.bottom) * 0.5f;
            d2d_context_->DrawRoundedRectangle(
                D2D1::RoundedRect({cx - 5.5f, cy - 2.6f, cx + 0.5f, cy + 2.6f}, 2.4f, 2.4f),
                text_white_brush_.Get(), 1.2f
            );
            d2d_context_->DrawRoundedRectangle(
                D2D1::RoundedRect({cx - 0.5f, cy - 2.6f, cx + 5.5f, cy + 2.6f}, 2.4f, 2.4f),
                text_white_brush_.Get(), 1.2f
            );
        }

        // 3. Плейлист (3 минималистичные полоски)
        if (playlist_open_ && glass_chip_active_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(playlist_btn_rect_, 11.0f, 11.0f), glass_chip_active_.Get());
        } else if (pt_in_rect(playlist_btn_rect_, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(playlist_btn_rect_, 11.0f, 11.0f), glass_hover_.Get());
        }
        {
            const float cx = (playlist_btn_rect_.left + playlist_btn_rect_.right) * 0.5f;
            const float cy = (playlist_btn_rect_.top + playlist_btn_rect_.bottom) * 0.5f;
            d2d_context_->DrawLine({cx - 5.0f, cy - 3.6f}, {cx + 5.0f, cy - 3.6f}, text_white_brush_.Get(), 1.3f);
            d2d_context_->DrawLine({cx - 5.0f, cy},        {cx + 5.0f, cy},        text_white_brush_.Get(), 1.3f);
            d2d_context_->DrawLine({cx - 5.0f, cy + 3.6f}, {cx + 5.0f, cy + 3.6f}, text_white_brush_.Get(), 1.3f);
        }
    }

    draw_glass_surface(top_controls_rect_, 11.0f, false, 1.0f);
    for (int i = 0; i < 3; ++i) {
        const D2D1_RECT_F& r = win_btn_rects_[i];
        if (pt_in_rect(r, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(r, 11.0f, 11.0f), glass_hover_.Get());
        }
        const float cx = (r.left + r.right) * 0.5f;
        const float cy = (r.top + r.bottom) * 0.5f;
        if (!text_white_brush_) continue;
        if (i == 0) {
            d2d_context_->DrawLine({cx - 4.5f, cy}, {cx + 4.5f, cy}, text_white_brush_.Get(), 1.0f);
        } else if (i == 1) {
            d2d_context_->DrawRectangle({cx - 4.0f, cy - 4.0f, cx + 4.0f, cy + 4.0f}, text_white_brush_.Get(), 1.0f);
        } else {
            d2d_context_->DrawLine({cx - 4.0f, cy - 4.0f}, {cx + 4.0f, cy + 4.0f}, text_white_brush_.Get(), 1.1f);
            d2d_context_->DrawLine({cx + 4.0f, cy - 4.0f}, {cx - 4.0f, cy + 4.0f}, text_white_brush_.Get(), 1.1f);
        }
    }
    (void)dip_w;
}

void OverlayWindow::draw_play_capsule() {
    draw_glass_surface(play_capsule_rect_, kCapsuleRadius, false, 1.0f);
    if (pt_in_rect(play_capsule_rect_, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
        const D2D1_RECT_F inner{
            play_capsule_rect_.left + 6.0f, play_capsule_rect_.top + 6.0f,
            play_capsule_rect_.right - 6.0f, play_capsule_rect_.bottom - 6.0f
        };
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(inner, 26.0f, 26.0f), glass_hover_.Get());
    }

    const float cx = (play_capsule_rect_.left + play_capsule_rect_.right) * 0.5f;
    const float cy = (play_capsule_rect_.top + play_capsule_rect_.bottom) * 0.5f;
    if (!text_white_brush_) return;

    if (!state_.paused) {
        d2d_context_->FillRoundedRectangle(
            D2D1::RoundedRect({cx - 7.0f, cy - 8.5f, cx - 2.2f, cy + 8.5f}, 1.5f, 1.5f),
            text_white_brush_.Get());
        d2d_context_->FillRoundedRectangle(
            D2D1::RoundedRect({cx + 2.2f, cy - 8.5f, cx + 7.0f, cy + 8.5f}, 1.5f, 1.5f),
            text_white_brush_.Get());
    } else if (d2d_factory_) {
        ComPtr<ID2D1PathGeometry> tri;
        if (SUCCEEDED(d2d_factory_->CreatePathGeometry(&tri))) {
            ComPtr<ID2D1GeometrySink> sink;
            if (SUCCEEDED(tri->Open(&sink))) {
                sink->BeginFigure({cx - 5.5f, cy - 8.5f}, D2D1_FIGURE_BEGIN_FILLED);
                sink->AddLine({cx + 8.5f, cy});
                sink->AddLine({cx - 5.5f, cy + 8.5f});
                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                sink->Close();
                d2d_context_->FillGeometry(tri.Get(), text_white_brush_.Get());
            }
        }
    }
}

void OverlayWindow::draw_scrubber_capsule() {
    draw_glass_surface(scrub_capsule_rect_, kCapsuleRadius, false, 1.0f);

    const float t = std::clamp(scrub_thumb_expand_, 0.0f, 1.0f);
    const float track_h = 5.0f + 3.0f * t; // 5px -> 8px
    const float cy = (scrub_capsule_rect_.top + scrub_capsule_rect_.bottom) * 0.5f;
    const bool show_times = scrub_capsule_rect_.right - scrub_capsule_rect_.left >= 210.0f;
    const float left = scrub_capsule_rect_.left + (show_times ? 72.0f : 20.0f);
    const float right = scrub_capsule_rect_.right - (show_times ? 78.0f : 20.0f);
    if (right <= left) {
        track_rect_ = {};
        return;
    }

    const double frac = std::clamp(scrubbing_ ? scrub_fraction_ : state_.position_fraction(), 0.0, 1.0);
    const double cur_sec = scrubbing_ ? (frac * state_.duration) : state_.time_pos;

    if (show_times && badge_format_ && text_white_brush_) {
        const std::wstring elapsed = format_media_time(cur_sec);
        const std::wstring remain = format_remaining_time(cur_sec, state_.duration);
        d2d_context_->DrawTextW(elapsed.c_str(), static_cast<UINT32>(elapsed.size()),
                                badge_format_.Get(),
                                {scrub_capsule_rect_.left + 12.0f, cy - 10.0f, left - 10.0f, cy + 10.0f},
                                text_white_brush_.Get());
        d2d_context_->DrawTextW(remain.c_str(), static_cast<UINT32>(remain.size()),
                                badge_format_.Get(),
                                {right + 10.0f, cy - 10.0f, scrub_capsule_rect_.right - 12.0f, cy + 10.0f},
                                text_white_brush_.Get());
    }

    track_rect_ = D2D1::RectF(left, cy - track_h * 0.5f, right, cy + track_h * 0.5f);
    const float split_x = left + static_cast<float>(frac) * (right - left);

    if (track_bg_brush_) {
        d2d_context_->FillRoundedRectangle(
            D2D1::RoundedRect(track_rect_, track_h * 0.5f, track_h * 0.5f),
            track_bg_brush_.Get());
    }
    if (track_fg_brush_ && split_x > left) {
        d2d_context_->FillRoundedRectangle(
            D2D1::RoundedRect({left, track_rect_.top, split_x, track_rect_.bottom},
                              track_h * 0.5f, track_h * 0.5f),
            track_fg_brush_.Get());
    }

    const float thumb_w = 17.0f + (40.0f - 17.0f) * t;
    const float thumb_h = 17.0f + (26.0f - 17.0f) * t;
    const float thumb_r = thumb_h * 0.5f;
    const float tx = std::clamp(split_x - thumb_w * 0.5f, left - thumb_w * 0.35f, right - thumb_w * 0.65f);
    thumb_rect_ = D2D1::RectF(tx, cy - thumb_h * 0.5f, tx + thumb_w, cy + thumb_h * 0.5f);

    if (t < 0.05f) {
        if (thumb_fill_brush_) {
            d2d_context_->FillRoundedRectangle(
                D2D1::RoundedRect(thumb_rect_, thumb_r, thumb_r),
                thumb_fill_brush_.Get());
        }
    } else {
        draw_glass_surface(thumb_rect_, thumb_r, false, 0.60f + 0.40f * t);
    }
}

void OverlayWindow::draw_controls_capsule() {
    draw_glass_surface(ctl_capsule_rect_, kCapsuleRadius, false, 1.0f);

    const bool sp_on = (active_popup_ == ActivePopupMenu::Speed);
    const bool sp_hov = pt_in_rect(speed_chip_rect_, cursor_dip_.x, cursor_dip_.y);
    ID2D1SolidColorBrush* chip_bg = sp_on ? glass_chip_active_.Get() : (sp_hov ? glass_hover_.Get() : glass_hover_.Get());
    if (chip_bg) {
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(speed_chip_rect_, 19.0f, 19.0f), chip_bg);
    }

    if (badge_format_ && text_white_brush_) {
        const std::wstring sp_lbl = format_speed_chip(state_.speed);
        d2d_context_->DrawTextW(sp_lbl.c_str(), static_cast<UINT32>(sp_lbl.size()),
                                badge_format_.Get(), speed_chip_rect_, text_white_brush_.Get());
    }

    auto draw_ic_bg = [&](const D2D1_RECT_F& r, bool active) {
        if (active && glass_chip_active_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(r, 26.0f, 26.0f), glass_chip_active_.Get());
        } else if (pt_in_rect(r, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(r, 26.0f, 26.0f), glass_hover_.Get());
        }
    };

    draw_ic_bg(av_btn_rect_, active_popup_ == ActivePopupMenu::AudioSubtitles);
    draw_ic_bg(vol_btn_rect_, false);
    draw_ic_bg(fs_btn_rect_, fullscreen_);

    if (badge_format_ && text_white_brush_) {
        d2d_context_->DrawTextW(L"CC", 2, badge_format_.Get(), av_btn_rect_, text_white_brush_.Get());
        const wchar_t* vol_txt = state_.muted ? L"🔇" : L"🔊";
        d2d_context_->DrawTextW(vol_txt, static_cast<UINT32>(wcslen(vol_txt)),
                                badge_format_.Get(), vol_btn_rect_, text_white_brush_.Get());
        const wchar_t* fs_txt = fullscreen_ ? L"⤡" : L"⛶";
        d2d_context_->DrawTextW(fs_txt, static_cast<UINT32>(wcslen(fs_txt)),
                                badge_format_.Get(), fs_btn_rect_, text_white_brush_.Get());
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

    float text_w = 88.0f;
    constexpr float text_h = 24.0f;
    ComPtr<IDWriteTextLayout> layout;

    if (dwrite_factory_) {
        IDWriteTextFormat* fmt = badge_format_ ? badge_format_.Get() : text_format_.Get();
        if (fmt && SUCCEEDED(dwrite_factory_->CreateTextLayout(
                label.c_str(), static_cast<UINT32>(label.size()),
                fmt, 340.0f, text_h, &layout))) {
            ComPtr<IDWriteInlineObject> ellipsis;
            dwrite_factory_->CreateEllipsisTrimmingSign(fmt, &ellipsis);
            DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
            layout->SetTrimming(&trimming, ellipsis.Get());

            DWRITE_TEXT_METRICS m{};
            if (SUCCEEDED(layout->GetMetrics(&m))) {
                text_w = std::clamp(m.width + 16.0f, 68.0f, 340.0f);
            }
        }
    }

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
    const float bottom = scrub_capsule_rect_.top - 12.0f;
    const float top = bottom - card_h;

    draw_glass_surface({left, top, left + card_w, bottom}, 14.0f, true, 1.0f);

    if (preview_bitmap_) {
        const float ix = left + (card_w - img_w) * 0.5f;
        const float iy = top + 6.0f;
        d2d_context_->DrawBitmap(preview_bitmap_.Get(), {ix, iy, ix + img_w, iy + img_h});
    }

    if (layout && text_white_brush_) {
        const float tx = left + (card_w - text_w) * 0.5f;
        const float ty = bottom - text_h - 3.0f;
        d2d_context_->DrawTextLayout({tx, ty}, layout.Get(), text_white_brush_.Get());
    }
}

void OverlayWindow::draw_button_tooltip(float dip_w, float dip_h) {
    if (!d2d_context_ || !dwrite_factory_ || !badge_format_ || !text_white_brush_ || scrubbing_) return;

    enum class Area { Top, Controls, Playlist };
    struct Tip {
        D2D1_RECT_F rect;
        const wchar_t* text;
        Area area;
    };

    const Tip tips[] = {
        {settings_btn_rect_,       L"Настройки",                                        Area::Top},
        {url_btn_rect_,            L"Открыть URL",                                      Area::Top},
        {playlist_btn_rect_,       L"Плейлист (P)",                                     Area::Top},
        {win_btn_rects_[0],        L"Свернуть",                                         Area::Top},
        {win_btn_rects_[1],        maximized_ ? L"Восстановить" : L"Развернуть",  Area::Top},
        {win_btn_rects_[2],        L"Закрыть",                                          Area::Top},
        {play_capsule_rect_,       state_.paused ? L"Воспроизвести (Пробел)" : L"Пауза (Пробел)", Area::Controls},
        {speed_chip_rect_,         L"Скорость воспроизведения",                         Area::Controls},
        {av_btn_rect_,             L"Аудио и субтитры",                                 Area::Controls},
        {vol_btn_rect_,            state_.muted ? L"Включить звук (M)" : L"Выключить звук (M)", Area::Controls},
        {fs_btn_rect_,             fullscreen_ ? L"Обычный режим (F)" : L"Во весь экран (F)", Area::Controls},
        {playlist_add_btn_rect_,   L"Добавить файлы (Ctrl+Shift+O)",                    Area::Playlist},
        {playlist_clear_btn_rect_, L"Очистить плейлист",                                Area::Playlist},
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

    const UINT32 len = static_cast<UINT32>(wcslen(active->text));
    ComPtr<IDWriteTextLayout> layout;
    if (FAILED(dwrite_factory_->CreateTextLayout(
            active->text, len, badge_format_.Get(), 400.0f, 24.0f, &layout)) || !layout) {
        return;
    }
    DWRITE_TEXT_METRICS metrics{};
    layout->GetMetrics(&metrics);

    const float pad_x = 10.0f;
    const float w = std::ceil(metrics.widthIncludingTrailingWhitespace) + pad_x * 2.0f;
    const float h = 24.0f;
    const float center_x = (active->rect.left + active->rect.right) * 0.5f;
    const float left = std::clamp(center_x - w * 0.5f, 8.0f, std::max(8.0f, dip_w - w - 8.0f));
    const float top = active->area == Area::Top
        ? std::min(dip_h - h - 8.0f, active->rect.bottom + 6.0f)
        : std::max(8.0f, active->rect.top - h - 6.0f);
    const D2D1_RECT_F card{left, top, left + w, top + h};

    draw_glass_surface(card, 8.0f, true, 1.0f);
    d2d_context_->DrawTextW(active->text, len, badge_format_.Get(), card, text_white_brush_.Get(),
                            D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

void OverlayWindow::draw_osd(float dip_w) {
    if (!osd_visible_ || osd_text_.empty() || !osd_format_ || !text_white_brush_) return;
    const float w = std::clamp(static_cast<float>(osd_text_.size()) * 11.0f + 36.0f, 120.0f, 420.0f);
    const D2D1_RECT_F r{(dip_w - w) * 0.5f, 48.0f, (dip_w + w) * 0.5f, 88.0f};
    draw_glass_surface(r, 20.0f, true, 1.0f);
    d2d_context_->DrawTextW(osd_text_.c_str(), static_cast<UINT32>(osd_text_.size()),
                            osd_format_.Get(), r, text_white_brush_.Get());
}

void OverlayWindow::render() {
    if (!ensure_device_resources()) return;

    const float dip_w = static_cast<float>(pixel_w_) * 96.0f / dpi_;
    const float dip_h = static_cast<float>(pixel_h_) * 96.0f / dpi_;
    layout_hud_geometry(dip_w, dip_h);

    d2d_context_->BeginDraw();
    d2d_context_->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));

    if (home) {
        draw_home(dip_w, dip_h);
        draw_top_bar(dip_w);
        draw_playlist_drawer(dip_w, dip_h);
    } else if (hud_visible_ && hud_alpha_ > 0.01f) {
        draw_top_bar(dip_w);
        draw_play_capsule();
        draw_scrubber_capsule();
        draw_controls_capsule();
        draw_timeline_tooltip(dip_w);
        draw_popup_menus(dip_w, dip_h);
        draw_playlist_drawer(dip_w, dip_h);
        draw_button_tooltip(dip_w, dip_h);
    }
    draw_osd(dip_w);

    if (FAILED(d2d_context_->EndDraw())) {
        release_device_resources();
        return;
    }
    if (FAILED(swap_chain_->Present(1, 0))) {
        release_device_resources();
    }
}
