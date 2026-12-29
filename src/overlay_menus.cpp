#include "overlay_window.hpp"

#include <algorithm>
#include <cmath>
#include <format>

#include "playback_format.hpp"

void OverlayWindow::draw_popup_menus() {
    popup_rows_.clear();
    const auto& layout = popup_layout_;
    if (layout.opacity <= 0.f) return;

    const auto [scale, pivot_x, pivot_y, offset_y] = layout.transform;
    D2D1::Matrix3x2F old_transform;
    d2d_context_->GetTransform(&old_transform);
    const D2D1::Matrix3x2F m =
        D2D1::Matrix3x2F::Translation(-pivot_x, -pivot_y) *
        D2D1::Matrix3x2F::Scale(scale, scale) *
        D2D1::Matrix3x2F::Translation(pivot_x, pivot_y + offset_y);
    d2d_context_->SetTransform(m * old_transform);

    draw_themed_glass(layout.panel, kMenuRadius, pip_ ? hud_glass() : design_theme::hud_menu, layout.opacity);
    d2d_context_->PushAxisAlignedClip(layout.clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    const auto& panel = layout.panel;
    const bool compact = layout.compact;
    const float hdr_h = layout.header_height;
    float y = layout.clip.top - layout.scroll;
    auto draw_header = [&](const wchar_t* title) {
        if (y + hdr_h >= layout.clip.top && y <= layout.clip.bottom && title_format_ && text_muted_brush_) {
            const float pad_t = compact ? 3.0f : 6.0f;
            d2d_context_->DrawTextW(title, static_cast<UINT32>(wcslen(title)),
                                    title_format_.Get(),
                                    {panel.left + 14.0f, y + pad_t, panel.right - 10.0f, y + hdr_h - 2.0f},
                                    text_muted_brush_.Get());
        }
        y += hdr_h;
    };

    auto draw_divider = [&] {
        if (glass_divider_) {
            d2d_context_->FillRectangle({panel.left + 16.0f, y + 6.0f, panel.right - 16.0f, y + 7.0f},
                                        glass_divider_.Get());
        }
        y += layout.divider_height;
    };

    auto draw_row = [&](PopupAction action, double speed, int64_t track_id,
                        const std::wstring& label, const std::wstring& right_hint, bool checked) {
        const auto row_rc = layout.row_at(y);
        y = row_rc.bottom;
        const auto hit_rc = layout.hit_bounds(row_rc);
        if (!hit_rc) return;
        const int hit_idx = static_cast<int>(popup_rows_.size());
        popup_rows_.push_back({action, speed, track_id, *hit_rc});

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

    visit_popup_content(active_popup_, state_, upscaler_preset_, draw_header, draw_row, draw_divider);

    d2d_context_->PopAxisAlignedClip();
    d2d_context_->SetTransform(old_transform);
}

void OverlayWindow::draw_playlist_drawer() {
    const auto& layout = playlist_layout_;
    if (layout.opacity <= 0.f) return;
    const auto [left, top, right, bottom] = layout.panel;
    const float pw = right - left;
    const float t = layout.opacity;
    draw_themed_glass(playlist_layout_.panel, kMenuRadius, design_theme::playlist, t);

    // Заголовок панели
    if (title_format_ && text_muted_brush_) {
        const std::wstring hdr = std::format(L"Плейлист ({})", playlist_.size());
        d2d_context_->DrawTextW(hdr.c_str(), static_cast<UINT32>(hdr.size()),
                                title_format_.Get(),
                                {left + 16.0f, top + 12.0f, left + pw - 16.0f, top + 30.0f},
                                text_muted_brush_.Get());
    }

    const auto hovered = playlist_open_ ? layout.target_at(cursor_dip_.x, cursor_dip_.y) : HudTarget{};
    const auto& clip_rc = layout.clip;
    const float list_bottom = clip_rc.bottom;
    d2d_context_->PushAxisAlignedClip(clip_rc, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    for (size_t i = layout.viewport.first(); i < layout.viewport.end(); ++i) {
        const float ry = layout.viewport.row_top(i);
        const D2D1_RECT_F row_rc{clip_rc.left, ry, clip_rc.right, ry + PlaylistViewport::row_height};
        const bool is_cur = i == playlist_.current_index();
        if (is_cur && glass_chip_active_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(row_rc, 12.0f, 12.0f), glass_chip_active_.Get());
        } else if (hovered.button == HudButton::Row && hovered.index == i && glass_hover_) {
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

    auto draw_footer_btn = [&](const D2D1_RECT_F& r, const wchar_t* lbl) {
        if (pt_in_rect(r, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(r, 12.0f, 12.0f), glass_hover_.Get());
        }
        if (badge_format_ && text_white_brush_) {
            d2d_context_->DrawTextW(lbl, static_cast<UINT32>(wcslen(lbl)),
                                    badge_format_.Get(), r, text_white_brush_.Get());
        }
    };
    draw_footer_btn(playlist_layout_.add, L"+ Добавить");
    draw_footer_btn(playlist_layout_.clear, L"Очистить");
}
