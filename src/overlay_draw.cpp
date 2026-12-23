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

void OverlayWindow::draw_themed_glass(const D2D1_RECT_F& rect, float radius,
                                      const design_theme::Glass& glass, float alpha) {
    if (!theme_brush_ || rect.right <= rect.left + 1.f || rect.bottom <= rect.top + 1.f) return;
    radius = std::min(radius, std::min(rect.right - rect.left, rect.bottom - rect.top) * .5f);
    const auto shape = D2D1::RoundedRect(rect, radius, radius);
    theme_brush_->SetColor(D2D1::ColorF(glass.fill, glass.opacity * alpha));
    d2d_context_->FillRoundedRectangle(shape, theme_brush_.Get());
    if (theme_sheen_ && glass.shine > 0.f) {
        theme_sheen_->SetStartPoint({rect.left, rect.top});
        theme_sheen_->SetEndPoint({rect.right, rect.bottom + (rect.bottom - rect.top)});
        theme_sheen_->SetOpacity(glass.shine * alpha);
        d2d_context_->FillRoundedRectangle(shape, theme_sheen_.Get());
    }
    const D2D1_RECT_F inside{rect.left + .5f, rect.top + .5f, rect.right - .5f, rect.bottom - .5f};
    theme_brush_->SetColor(D2D1::ColorF(glass.rim, glass.rim_opacity * alpha));
    d2d_context_->DrawRoundedRectangle(D2D1::RoundedRect(inside, radius - .5f, radius - .5f),
                                        theme_brush_.Get(), 1.f);
}

void OverlayWindow::layout_hud_geometry(float dip_w, float dip_h) {
    using namespace design_theme;
    if (pip_) {
        top_bar_rect_ = {};
        playlist_btn_rect_ = {};
        url_btn_rect_ = {};
        settings_btn_rect_ = {};
        for (auto& r : win_btn_rects_) r = {};
        speed_chip_rect_ = {};
        av_btn_rect_ = {};

        constexpr float cap_h = 38.0f;
        constexpr float side_pad = 12.0f;
        constexpr float gap = 6.0f;
        constexpr float ctl_w = 132.0f;
        const float bottom = dip_h - 12.0f;
        const float top = bottom - cap_h;
        play_capsule_rect_ = D2D1::RectF(side_pad, top, side_pad + cap_h, bottom);
        ctl_capsule_rect_ = D2D1::RectF(dip_w - side_pad - ctl_w, top, dip_w - side_pad, bottom);
        scrub_capsule_rect_ = D2D1::RectF(
            play_capsule_rect_.right + gap,
            top,
            std::max(play_capsule_rect_.right + gap + 1.0f, ctl_capsule_rect_.left - gap),
            bottom
        );
        const float cy = (top + bottom) * 0.5f;
        speed_chip_rect_ = D2D1::RectF(ctl_capsule_rect_.left + 5.0f, cy - 14.0f, ctl_capsule_rect_.left + 57.0f, cy + 14.0f);
        vol_btn_rect_    = D2D1::RectF(ctl_capsule_rect_.left + 61.0f, cy - 16.0f, ctl_capsule_rect_.left + 93.0f, cy + 16.0f);
        fs_btn_rect_     = D2D1::RectF(ctl_capsule_rect_.left + 96.0f, cy - 16.0f, ctl_capsule_rect_.left + 128.0f, cy + 16.0f);
        pip_close_btn_rect_ = D2D1::RectF(dip_w - 38.0f, 10.0f, dip_w - 10.0f, 38.0f);
        const float pop_w = 34.0f;
        const float pop_h = 104.0f;
        const float vcx = (vol_btn_rect_.left + vol_btn_rect_.right) * 0.5f;
        const float pop_bottom = ctl_capsule_rect_.top - 8.0f;
        vol_popover_rect_ = D2D1::RectF(vcx - pop_w * 0.5f, pop_bottom - pop_h, vcx + pop_w * 0.5f, pop_bottom);
        vol_track_rect_ = D2D1::RectF(vcx - 2.0f, vol_popover_rect_.top + 14.0f, vcx + 2.0f, vol_popover_rect_.bottom - 14.0f);
        return;
    }
    pip_close_btn_rect_ = {};

    const bool expanded = fullscreen_ || maximized_;
    const float inset = expanded ? 0.f : top_inset;
    const float y = expanded ? 0.f : top_y;
    const float right_edge = std::max(inset + 1.f, dip_w - inset);
    top_bar_rect_ = {inset, y, right_edge, y + top_height};
    const float right = right_edge - top_right_padding;
    const float buttons_y = y + 7.f;
    const auto button = [&](int from_right) {
        const float x = right - top_button_width * static_cast<float>(from_right);
        return D2D1::RectF(x, buttons_y, x + top_button_width, buttons_y + 36.f);
    };
    playlist_btn_rect_ = button(6);
    url_btn_rect_ = button(5);
    settings_btn_rect_ = button(4);
    for (int i = 0; i < 3; ++i) win_btn_rects_[i] = button(3 - i);

    const float bottom = dip_h - kBottomMargin;
    const float top = bottom - kCapsuleHeight;
    const float ctl_w = 258.0f;
    const float max_pad = std::clamp(
        (dip_w - kCapsuleHeight - ctl_w - 2.0f * kCapsuleGap - 100.0f) * 0.5f,
        12.0f, 160.0f
    );
    float side_pad = std::clamp((dip_w - hud_width) * .5f, 12.0f, max_pad);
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
        r = D2D1::RectF(x, cy - 22.0f, x + 52.0f, cy + 22.0f);
        x += 56.0f;
    };
    make_ic(av_btn_rect_);
    make_ic(vol_btn_rect_);
    make_ic(fs_btn_rect_);
    const float pop_w = pip_ ? 34.0f : 38.0f;
    const float pop_h = pip_ ? 104.0f : 124.0f;
    const float vcx = (vol_btn_rect_.left + vol_btn_rect_.right) * 0.5f;
    const float pop_bottom = ctl_capsule_rect_.top - 8.0f;
    vol_popover_rect_ = D2D1::RectF(vcx - pop_w * 0.5f, pop_bottom - pop_h, vcx + pop_w * 0.5f, pop_bottom);
    vol_track_rect_ = D2D1::RectF(vcx - 2.0f, vol_popover_rect_.top + 14.0f, vcx + 2.0f, vol_popover_rect_.bottom - 14.0f);
}

void OverlayWindow::draw_volume_popover() {
    if ((!vol_hovered_ && !vol_dragging_) || active_popup_ != ActivePopupMenu::None) return;
    if (vol_popover_rect_.right <= vol_popover_rect_.left) return;

    auto g = design_theme::hud;
    if (pip_) g.opacity = 1.0f - (1.0f - g.opacity) * 0.5f;
    draw_themed_glass(vol_popover_rect_, (vol_popover_rect_.right - vol_popover_rect_.left) * 0.5f, g);

    const float t_left = vol_track_rect_.left;
    const float t_right = vol_track_rect_.right;
    const float t_top = vol_track_rect_.top;
    const float t_bottom = vol_track_rect_.bottom;
    const float cx = (t_left + t_right) * 0.5f;

    if (track_bg_brush_) {
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(vol_track_rect_, 2.0f, 2.0f), track_bg_brush_.Get());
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

void OverlayWindow::draw_top_bar() {
    draw_themed_glass(top_bar_rect_, fullscreen_ || maximized_ ? .5f : design_theme::top_radius,
                      design_theme::top_bar);
    if (!theme_brush_) return;
    theme_brush_->SetColor(D2D1::ColorF(0xf1f3ff));

    const float left = top_bar_rect_.left + 18.f;
    const float y = top_bar_rect_.top;
    if (!home_logo_) load_home_logo();
    if (home_logo_) d2d_context_->DrawBitmap(home_logo_.Get(), D2D1::RectF(left, y + 11, left + 28, y + 39));
    if (brand_format_) {
        const float title_x = left + (home_logo_ ? 42.f : 0.f);
        const D2D1_RECT_F label{title_x, y, std::max(title_x, playlist_btn_rect_.left), top_bar_rect_.bottom};
        d2d_context_->DrawTextW(L"NoxPlayer", 9, brand_format_.Get(), label, theme_brush_.Get(),
                                D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    const auto center = [](const D2D1_RECT_F& r) {
        return D2D1::Point2F((r.left + r.right) * .5f, (r.top + r.bottom) * .5f);
    };
    const auto hover = [&](const D2D1_RECT_F& r) {
        if (glass_hover_ && pt_in_rect(r, cursor_dip_.x, cursor_dip_.y))
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(r, 8.f, 8.f), glass_hover_.Get());
    };
    hover(playlist_btn_rect_);
    if (playlist_open_ && glass_chip_active_) {
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(playlist_btn_rect_, 8.f, 8.f),
                                           glass_chip_active_.Get());
    }
    const auto list = center(playlist_btn_rect_);
    for (float dy : {-4.f, 0.f, 4.f})
        d2d_context_->DrawLine({list.x - 6.f, list.y + dy}, {list.x + 6.f, list.y + dy},
                               theme_brush_.Get(), 1.3f);
    hover(url_btn_rect_);
    if (badge_format_) {
        d2d_context_->DrawTextW(L"URL", 3, badge_format_.Get(), url_btn_rect_, theme_brush_.Get());
    }
    hover(settings_btn_rect_);
    const auto gear = center(settings_btn_rect_);
    d2d_context_->DrawEllipse(D2D1::Ellipse(gear, 3.6f, 3.6f), theme_brush_.Get(), 1.25f);
    for (int i = 0; i < 6; ++i) {
        const float angle = static_cast<float>(i) * (3.14159265f / 3.f);
        const float dx = std::cos(angle), dy = std::sin(angle);
        d2d_context_->DrawLine({gear.x + dx * 3.8f, gear.y + dy * 3.8f},
                               {gear.x + dx * 5.6f, gear.y + dy * 5.6f}, theme_brush_.Get(), 1.4f);
    }
    for (const auto& rect : win_btn_rects_) hover(rect);
    const auto minimize = center(win_btn_rects_[0]);
    d2d_context_->DrawLine({minimize.x - 9.f, minimize.y}, {minimize.x + 9.f, minimize.y}, theme_brush_.Get());
    const auto maximize = center(win_btn_rects_[1]);
    d2d_context_->DrawRectangle({maximize.x - 4.f, maximize.y - 4.f, maximize.x + 4.f, maximize.y + 4.f},
                                theme_brush_.Get());
    const auto close = center(win_btn_rects_[2]);
    d2d_context_->DrawLine({close.x - 4.f, close.y - 4.f}, {close.x + 4.f, close.y + 4.f}, theme_brush_.Get());
    d2d_context_->DrawLine({close.x + 4.f, close.y - 4.f}, {close.x - 4.f, close.y + 4.f}, theme_brush_.Get());
}

void OverlayWindow::draw_play_capsule() {
    const float radius = pip_ ? 19.0f : kCapsuleRadius;
    auto hud_glass = design_theme::hud;
    if (pip_) hud_glass.opacity = 1.0f - (1.0f - hud_glass.opacity) * 0.5f;
    draw_themed_glass(play_capsule_rect_, radius, hud_glass);
    if (pt_in_rect(play_capsule_rect_, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
        const float inset = pip_ ? 4.0f : 6.0f;
        const D2D1_RECT_F inner{
            play_capsule_rect_.left + inset, play_capsule_rect_.top + inset,
            play_capsule_rect_.right - inset, play_capsule_rect_.bottom - inset
        };
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(inner, pip_ ? 15.0f : 26.0f, pip_ ? 15.0f : 26.0f), glass_hover_.Get());
    }

    const float cx = (play_capsule_rect_.left + play_capsule_rect_.right) * 0.5f;
    const float cy = (play_capsule_rect_.top + play_capsule_rect_.bottom) * 0.5f;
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
    auto hud_glass = design_theme::hud;
    if (pip_) hud_glass.opacity = 1.0f - (1.0f - hud_glass.opacity) * 0.5f;
    draw_themed_glass(scrub_capsule_rect_, pip_ ? 19.0f : kCapsuleRadius, hud_glass);

    const float t = std::clamp(scrub_thumb_expand_, 0.0f, 1.0f);
    const float track_h = pip_ ? (3.5f + 2.0f * t) : (5.0f + 3.0f * t);
    const float cy = (scrub_capsule_rect_.top + scrub_capsule_rect_.bottom) * 0.5f;
    const bool show_times = !pip_ && (scrub_capsule_rect_.right - scrub_capsule_rect_.left >= 210.0f);
    const float side = pip_ ? 14.0f : 20.0f;
    const float left = scrub_capsule_rect_.left + (show_times ? 72.0f : side);
    const float right = scrub_capsule_rect_.right - (show_times ? 78.0f : side);
    if (right <= left) {
        track_rect_ = {};
        return;
    }

    const double frac = std::clamp(scrubbing_ ? scrub_fraction_ : state_.position_fraction(), 0.0, 1.0);
    const double cur_sec = scrubbing_ ? (frac * state_.duration) : state_.time_pos;

    if (show_times && dwrite_factory_ && badge_format_ && text_white_brush_) {
        const std::wstring elapsed = format_media_time(cur_sec);
        const std::wstring remain = format_remaining_time(cur_sec, state_.duration);
        const float el_left = scrub_capsule_rect_.left + 12.0f;
        const float el_w = std::max(1.0f, (left - 10.0f) - el_left);
        const float rm_left = right + 10.0f;
        const float rm_w = std::max(1.0f, (scrub_capsule_rect_.right - 12.0f) - rm_left);

        if (!elapsed_layout_ || elapsed_text_ != elapsed) {
            elapsed_text_ = elapsed;
            elapsed_layout_.Reset();
            dwrite_factory_->CreateTextLayout(
                elapsed_text_.c_str(), static_cast<UINT32>(elapsed_text_.size()),
                badge_format_.Get(), el_w, 20.0f, &elapsed_layout_);
        }
        if (!remain_layout_ || remain_text_ != remain) {
            remain_text_ = remain;
            remain_layout_.Reset();
            dwrite_factory_->CreateTextLayout(
                remain_text_.c_str(), static_cast<UINT32>(remain_text_.size()),
                badge_format_.Get(), rm_w, 20.0f, &remain_layout_);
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
    auto hud_glass = design_theme::hud;
    if (pip_) hud_glass.opacity = 1.0f - (1.0f - hud_glass.opacity) * 0.5f;
    draw_themed_glass(ctl_capsule_rect_, pip_ ? 19.0f : kCapsuleRadius, hud_glass);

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
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(speed_chip_rect_, 14.0f, 14.0f), chip_bg);
        }
        draw_ic_bg(vol_btn_rect_, false);
        draw_ic_bg(fs_btn_rect_, false);
        if (badge_format_ && text_white_brush_) {
            const std::wstring sp_lbl = format_speed_chip(state_.speed);
            d2d_context_->DrawTextW(sp_lbl.c_str(), static_cast<UINT32>(sp_lbl.size()),
                                    badge_format_.Get(), speed_chip_rect_, text_white_brush_.Get());
            const wchar_t* vol_txt = state_.muted ? L"🔇" : L"🔊";
            d2d_context_->DrawTextW(vol_txt, static_cast<UINT32>(wcslen(vol_txt)),
                                    badge_format_.Get(), vol_btn_rect_, text_white_brush_.Get());
            const wchar_t* expand_txt = L"⤢";
            d2d_context_->DrawTextW(expand_txt, 1,
                                    badge_format_.Get(), fs_btn_rect_, text_white_brush_.Get());
        }
        return;
    }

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
        d2d_context_->DrawTextLayout({tx, ty}, layout, text_white_brush_.Get());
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
        {playlist_btn_rect_,       L"Плейлист (P)",                                     Area::Top},
        {settings_btn_rect_,       L"Настройки",                                        Area::Top},
        {url_btn_rect_,            L"Открыть URL",                                      Area::Top},
        {win_btn_rects_[0],        L"Свернуть",                                         Area::Top},
        {win_btn_rects_[1],        maximized_ ? L"Восстановить" : L"Развернуть",  Area::Top},
        {win_btn_rects_[2],        L"Закрыть",                                          Area::Top},
        {play_capsule_rect_,       state_.paused ? L"Воспроизвести (Пробел)" : L"Пауза (Пробел)", Area::Controls},
        {speed_chip_rect_,         L"Скорость воспроизведения",                         Area::Controls},
        {av_btn_rect_,             L"Аудио и субтитры",                                 Area::Controls},
        {vol_btn_rect_,            state_.muted ? L"Включить звук (M)" : L"Выключить звук (M)", Area::Controls},
        {fs_btn_rect_,             pip_ ? L"Развернуть плеер" : (fullscreen_ ? L"Обычный режим (F)" : L"Во весь экран (F)"), Area::Controls},
        {pip_close_btn_rect_,      L"Закрыть мини-окно",                                Area::Top},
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

    draw_glass_surface(card, 8.0f, true, 1.0f);
    d2d_context_->DrawTextLayout({left + pad_x, top}, tooltip_layout_.Get(), text_white_brush_.Get(),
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
        draw_top_bar();
        draw_playlist_drawer(dip_w, dip_h);
    } else if (hud_visible_ && hud_alpha_ > 0.01f) {
        if (!pip_) {
            draw_top_bar();
        } else {
            draw_themed_glass(pip_close_btn_rect_, 14.0f, design_theme::hud);
            if (pt_in_rect(pip_close_btn_rect_, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
                d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(pip_close_btn_rect_, 14.0f, 14.0f), glass_hover_.Get());
            }
            if (text_white_brush_) {
                const float cx = (pip_close_btn_rect_.left + pip_close_btn_rect_.right) * 0.5f;
                const float cy = (pip_close_btn_rect_.top + pip_close_btn_rect_.bottom) * 0.5f;
                d2d_context_->DrawLine({cx - 4.5f, cy - 4.5f}, {cx + 4.5f, cy + 4.5f}, text_white_brush_.Get(), 1.5f);
                d2d_context_->DrawLine({cx + 4.5f, cy - 4.5f}, {cx - 4.5f, cy + 4.5f}, text_white_brush_.Get(), 1.5f);
            }
        }
        draw_play_capsule();
        draw_scrubber_capsule();
        draw_controls_capsule();
        draw_volume_popover();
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
