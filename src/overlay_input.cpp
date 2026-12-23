#include "overlay_window.hpp"

#include <windowsx.h>

#include <algorithm>
#include <cmath>

namespace {
inline float to_dip(int px, float dpi) {
    return dpi > 0.0f ? static_cast<float>(px) * 96.0f / dpi : static_cast<float>(px);
}
} // namespace

bool OverlayWindow::over_scrubber(float x, float y) const {
    return pt_in_rect({track_rect_.left - 8.0f, scrub_capsule_rect_.top + 6.0f,
                       track_rect_.right + 8.0f, scrub_capsule_rect_.bottom - 6.0f}, x, y);
}

// Closing a menu redraws it and can invalidate popup_rows_. Keep the action by value.
void OverlayWindow::activate_popup_row(PopupRowHit row) {
    set_popup_menu(ActivePopupMenu::None);
    switch (row.action) {
        case PopupAction::Speed:
            if (on_select_speed) on_select_speed(row.speed);
            break;
        case PopupAction::Audio:
            if (on_select_audio) on_select_audio(row.track_id);
            break;
        case PopupAction::Subtitles:
            if (on_select_sub) on_select_sub(row.track_id);
            break;
        case PopupAction::AddSubtitle:
            if (on_add_sub_file) on_add_sub_file();
            break;
    }
}

std::optional<size_t> OverlayWindow::playlist_row_at(float x, float y) const {
    if (!playlist_open_ || x < playlist_panel_rect_.left + 6.0f || x > playlist_panel_rect_.right - 6.0f) {
        return {};
    }
    return playlist_viewport_.hit_test(y);
}

double OverlayWindow::fraction_from_x(float dip_x) const {
    const float w = track_rect_.right - track_rect_.left;
    if (w <= 1.0f) return 0.0;
    return std::clamp(static_cast<double>(dip_x - track_rect_.left) / static_cast<double>(w), 0.0, 1.0);
}

double OverlayWindow::volume_from_y(float dip_y) const {
    const float h = vol_track_rect_.bottom - vol_track_rect_.top;
    if (h <= 1.0f) return 100.0;
    const double frac = std::clamp(static_cast<double>(vol_track_rect_.bottom - dip_y) / static_cast<double>(h), 0.0, 1.0);
    return frac * 150.0;
}

bool OverlayWindow::over_volume_area(float dip_x, float dip_y) const {
    if (home || active_popup_ != ActivePopupMenu::None) return false;
    if (pt_in_rect(vol_btn_rect_, dip_x, dip_y)) return true;
    if (vol_hovered_ || vol_dragging_) {
        const D2D1_RECT_F bridge{
            vol_popover_rect_.left - 4.0f,
            vol_popover_rect_.top - 4.0f,
            vol_popover_rect_.right + 4.0f,
            vol_btn_rect_.bottom
        };
        if (pt_in_rect(bridge, dip_x, dip_y)) return true;
    }
    return false;
}

int OverlayWindow::hit_test_resize_border(float dip_x, float dip_y) const {
    if (fullscreen_ || maximized_ || dpi_ <= 0.0f) return HTNOWHERE;
    const float dip_w = static_cast<float>(pixel_w_) * 96.0f / dpi_;
    const float dip_h = static_cast<float>(pixel_h_) * 96.0f / dpi_;
    constexpr float kBorder = 8.0f;

    const bool left   = dip_x >= 0.0f && dip_x < kBorder;
    const bool right  = dip_x <= dip_w && dip_x > dip_w - kBorder;
    const bool top    = dip_y >= 0.0f && dip_y < kBorder;
    const bool bottom = dip_y <= dip_h && dip_y > dip_h - kBorder;

    if (top && left) return HTTOPLEFT;
    if (top && right) return HTTOPRIGHT;
    if (bottom && left) return HTBOTTOMLEFT;
    if (bottom && right) return HTBOTTOMRIGHT;
    if (left) return HTLEFT;
    if (right) return HTRIGHT;
    if (top) return HTTOP;
    if (bottom) return HTBOTTOM;
    return HTNOWHERE;
}

int OverlayWindow::hover_target_id(float x, float y) const {
    if (pt_in_rect(playlist_btn_rect_, x, y)) return 1;
    if (pt_in_rect(url_btn_rect_, x, y)) return 2;
    if (pt_in_rect(settings_btn_rect_, x, y)) return 3;
    for (int i = 0; i < 3; ++i) {
        if (pt_in_rect(win_btn_rects_[i], x, y)) return 4 + i;
    }
    if (home) {
        if (pt_in_rect(home_url_, x, y)) return 20;
        if (pt_in_rect(home_file_, x, y) || pt_in_rect(home_drop_, x, y)) return 21;
        for (size_t i = 0; i < recent.items().size(); ++i) {
            if (pt_in_rect(cards_[i], x, y)) return 30 + static_cast<int>(i);
        }
        return 0;
    }
    if (playlist_open_) {
        if (pt_in_rect(playlist_add_btn_rect_, x, y)) return 50;
        if (pt_in_rect(playlist_clear_btn_rect_, x, y)) return 51;
        if (const auto row = playlist_row_at(x, y)) return 1000 + static_cast<int>(*row);
    }
    if (pt_in_rect(play_capsule_rect_, x, y)) return 60;
    if (pt_in_rect(speed_chip_rect_, x, y)) return 61;
    if (pt_in_rect(av_btn_rect_, x, y)) return 62;
    if (pt_in_rect(vol_btn_rect_, x, y)) return 63;
    if (pt_in_rect(fs_btn_rect_, x, y)) return 64;
    if (pt_in_rect(pip_close_btn_rect_, x, y)) return 65;
    return 0;
}

LRESULT CALLBACK OverlayWindow::wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    OverlayWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<OverlayWindow*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<OverlayWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    if (self) return self->handle_message(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT OverlayWindow::handle_message(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            BeginPaint(hwnd_, &paint);
            EndPaint(hwnd_, &paint);
            if (window_shown_ && !IsIconic(owner_hwnd_)) render();
            return 0;
        }
        case WM_TIMER: {
            if (wp == kTimerPopupAnim) {
                step_popup_animation();
                return 0;
            }
            if (wp == kTimerVideoClick) {
                KillTimer(hwnd_, kTimerVideoClick);
                if (!home && IsWindowEnabled(hwnd_) && on_toggle_play) on_toggle_play();
                return 0;
            }
            if (wp == kTimerOsdHide) {
                KillTimer(hwnd_, kTimerOsdHide);
                osd_visible_ = false;
                if (window_shown_) render();
                return 0;
            }
            break;
        }
        case WM_MOUSEMOVE: {
            const float x = to_dip(GET_X_LPARAM(lp), dpi_);
            const float y = to_dip(GET_Y_LPARAM(lp), dpi_);
            const int prev_hover = hover_target_id(cursor_dip_.x, cursor_dip_.y);
            const int next_hover = hover_target_id(x, y);
            cursor_dip_ = {x, y};

            if (!tracking_mouse_) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
                TrackMouseEvent(&tme);
                tracking_mouse_ = true;
            }
            if (on_pointer_move) on_pointer_move();

            const bool was_progress_hovered = progress_hovered_;
            const bool next_hovered = !home && over_scrubber(x, y);
            progress_hovered_ = next_hovered;

            const bool was_vol_hovered = vol_hovered_;
            const bool next_vol_hovered = over_volume_area(x, y);
            vol_hovered_ = next_vol_hovered;

            bool needs_render = (prev_hover != next_hover) ||
                                (was_progress_hovered != next_hovered) ||
                                (was_vol_hovered != next_vol_hovered);

            if (vol_dragging_) {
                needs_render = true;
                if (on_set_volume) on_set_volume(volume_from_y(y));
            } else if (scrubbing_) {
                scrub_fraction_ = fraction_from_x(x);
                hover_x_dip_ = x;
                needs_render = true;
                if (on_seek_fraction) on_seek_fraction(scrub_fraction_, ScrubPhase::Drag);
                if (on_request_thumbnail && state_.duration > 0.0) {
                    on_request_thumbnail(scrub_fraction_ * state_.duration);
                }
            } else if (next_hovered) {
                hover_fraction_ = fraction_from_x(x);
                hover_x_dip_ = x;
                needs_render = true;
                if (on_request_thumbnail && state_.duration > 0.0) {
                    on_request_thumbnail(hover_fraction_ * state_.duration);
                }
            } else if (was_progress_hovered) {
                clear_preview_thumbnail();
            }

            if (active_popup_ != ActivePopupMenu::None) {
                int new_hov = -1;
                for (int i = 0; i < static_cast<int>(popup_rows_.size()); ++i) {
                    if (pt_in_rect(popup_rows_[i].rect, x, y)) {
                        new_hov = i;
                        break;
                    }
                }
                if (hovered_popup_row_ != new_hov) {
                    hovered_popup_row_ = new_hov;
                    needs_render = true;
                }
            }

            if (needs_render && window_shown_) render();
            return 0;
        }
        case WM_MOUSELEAVE: {
            tracking_mouse_ = false;
            const bool needs_render =
                hover_target_id(cursor_dip_.x, cursor_dip_.y) != 0 ||
                progress_hovered_ ||
                vol_hovered_ ||
                hovered_popup_row_ != -1;
            cursor_dip_ = {-1000.0f, -1000.0f};
            progress_hovered_ = false;
            if (!vol_dragging_) vol_hovered_ = false;
            hovered_popup_row_ = -1;
            if (!scrubbing_) {
                clear_preview_thumbnail();
            }
            if (needs_render && window_shown_) render();
            return 0;
        }
        case WM_SETCURSOR: {
            if (LOWORD(lp) == HTCLIENT && owner_hwnd_ && dpi_ > 0.0f) {
                POINT pt{};
                if (GetCursorPos(&pt) && ScreenToClient(hwnd_, &pt)) {
                    const float x = to_dip(pt.x, dpi_);
                    const float y = to_dip(pt.y, dpi_);
                    const int hit = hit_test_resize_border(x, y);
                    if (hit != HTNOWHERE) {
                        LPCWSTR cursor_id = IDC_ARROW;
                        switch (hit) {
                            case HTLEFT:
                            case HTRIGHT:       cursor_id = IDC_SIZEWE; break;
                            case HTTOP:
                            case HTBOTTOM:      cursor_id = IDC_SIZENS; break;
                            case HTTOPLEFT:
                            case HTBOTTOMRIGHT: cursor_id = IDC_SIZENWSE; break;
                            case HTTOPRIGHT:
                            case HTBOTTOMLEFT:  cursor_id = IDC_SIZENESW; break;
                            default: break;
                        }
                        SetCursor(LoadCursorW(nullptr, cursor_id));
                        return TRUE;
                    }
                }
            }
            break;
        }
        case WM_LBUTTONDBLCLK: {
            const float x = to_dip(GET_X_LPARAM(lp), dpi_);
            const float y = to_dip(GET_Y_LPARAM(lp), dpi_);
            cursor_dip_ = {x, y};
            if (!home && !is_cursor_over_controls() && hit_test_resize_border(x, y) == HTNOWHERE) {
                KillTimer(hwnd_, kTimerVideoClick);
                if (pip_) {
                    if (on_exit_pip) on_exit_pip();
                } else {
                    if (on_toggle_fullscreen) on_toggle_fullscreen();
                }
                if (on_user_activity) on_user_activity();
                return 0;
            }
            [[fallthrough]];
        }
        case WM_LBUTTONDOWN: {
            const float x = to_dip(GET_X_LPARAM(lp), dpi_);
            const float y = to_dip(GET_Y_LPARAM(lp), dpi_);
            cursor_dip_ = {x, y};
            if (on_user_activity) on_user_activity();

            // 0. Изменение размера окна за края/углы
            if (owner_hwnd_) {
                const int resize_hit = hit_test_resize_border(x, y);
                if (resize_hit != HTNOWHERE) {
                    ReleaseCapture();
                    SendMessageW(owner_hwnd_, WM_NCLBUTTONDOWN, static_cast<WPARAM>(resize_hit), 0);
                    return 0;
                }
            }

            // 1. Клик по боковой панели плейлиста
            if (playlist_open_ && pt_in_rect(playlist_panel_rect_, x, y)) {
                if (pt_in_rect(playlist_add_btn_rect_, x, y)) {
                    if (on_add_playlist_files) on_add_playlist_files();
                    return 0;
                }
                if (pt_in_rect(playlist_clear_btn_rect_, x, y)) {
                    if (on_clear_playlist) on_clear_playlist();
                    return 0;
                }
                if (const auto row = playlist_row_at(x, y); row && on_select_playlist_item) {
                    on_select_playlist_item(*row);
                }
                return 0;
            }

            // 2. Клик по открытому попап-меню
            if (active_popup_ != ActivePopupMenu::None && pt_in_rect(popup_rect_, x, y)) {
                for (const auto& row : popup_rows_) {
                    if (!pt_in_rect(row.rect, x, y)) continue;
                    activate_popup_row(row);
                    return 0;
                }
                return 0;
            }

            // 2.5. Клик по ползунку громкости
            if ((vol_hovered_ || vol_dragging_) && pt_in_rect(vol_popover_rect_, x, y)) {
                vol_dragging_ = true;
                SetCapture(hwnd_);
                if (on_set_volume) on_set_volume(volume_from_y(y));
                render();
                return 0;
            }

            // Клик вне меню — закрываем попап
            if (active_popup_ != ActivePopupMenu::None &&
                !pt_in_rect(speed_chip_rect_, x, y) &&
                !pt_in_rect(av_btn_rect_, x, y)) {
                set_popup_menu(ActivePopupMenu::None);
            }

            // 3. Верхняя панель: кнопка плейлиста и оконные кнопки
            if (pt_in_rect(playlist_btn_rect_, x, y)) {
                toggle_playlist();
                return 0;
            }
            if (pt_in_rect(settings_btn_rect_, x, y)) {
                if (on_open_settings) on_open_settings();
                return 0;
            }
            if (pt_in_rect(url_btn_rect_, x, y)) {
                if (on_open_url) on_open_url(false);
                return 0;
            }
            if (pt_in_rect(win_btn_rects_[0], x, y)) { if (on_minimize) on_minimize(); return 0; }
            if (pt_in_rect(win_btn_rects_[1], x, y)) { if (on_maximize_restore) on_maximize_restore(); return 0; }
            if (pt_in_rect(win_btn_rects_[2], x, y)) { if (on_close) on_close(); return 0; }
            if (home) {
                if (pt_in_rect(home_url_, x, y)) {
                    if (on_open_url) on_open_url(true);
                } else if (pt_in_rect(home_file_, x, y) || pt_in_rect(home_drop_, x, y)) {
                    if (on_open_file) on_open_file();
                } else {
                    for (size_t i = 0; i < recent.items().size(); ++i) {
                        if (pt_in_rect(cards_[i], x, y)) {
                            if (on_recent) on_recent(recent.items()[i].path);
                            return 0;
                        }
                    }
                    if (owner_hwnd_) {
                        ReleaseCapture();
                        SendMessageW(owner_hwnd_, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                    }
                }
                return 0;
            }

            // 4. Капсулы внизу
            if (pip_ && pt_in_rect(pip_close_btn_rect_, x, y)) {
                if (on_close_pip) on_close_pip();
                return 0;
            }
            if (pt_in_rect(play_capsule_rect_, x, y)) {
                if (on_toggle_play) on_toggle_play();
                return 0;
            }
            if (pt_in_rect(speed_chip_rect_, x, y)) {
                set_popup_menu(ActivePopupMenu::Speed);
                return 0;
            }
            if (pt_in_rect(av_btn_rect_, x, y)) {
                set_popup_menu(ActivePopupMenu::AudioSubtitles);
                return 0;
            }
            if (pt_in_rect(vol_btn_rect_, x, y)) {
                if (on_toggle_mute) on_toggle_mute();
                return 0;
            }
            if (pt_in_rect(fs_btn_rect_, x, y)) {
                if (pip_) {
                    if (on_exit_pip) on_exit_pip();
                } else if (on_toggle_fullscreen) {
                    on_toggle_fullscreen();
                }
                return 0;
            }

            // 5. Начало скраббинга
            if (over_scrubber(x, y)) {
                scrubbing_ = true;
                SetCapture(hwnd_);
                scrub_fraction_ = fraction_from_x(x);
                if (!popup_timer_active_) {
                    SetTimer(hwnd_, kTimerPopupAnim, kPopupAnimMs, nullptr);
                    popup_timer_active_ = true;
                }
                if (on_seek_fraction) on_seek_fraction(scrub_fraction_, ScrubPhase::Begin);
                if (on_request_thumbnail && state_.duration > 0.0) {
                    on_request_thumbnail(scrub_fraction_ * state_.duration);
                }
                render();
                return 0;
            }

            // 6. Перетаскивание окна за верхнюю панель
            if (pt_in_rect(top_bar_rect_, x, y) && owner_hwnd_) {
                ReleaseCapture();
                SendMessageW(owner_hwnd_, WM_NCLBUTTONDOWN, HTCAPTION, 0);
                return 0;
            }

            // Windows sends the second press as WM_LBUTTONDBLCLK. Wait long
            // enough to distinguish a pause click from a fullscreen gesture.
            if (!SetTimer(hwnd_, kTimerVideoClick, GetDoubleClickTime(), nullptr) && on_toggle_play)
                on_toggle_play();
            return 0;
        }
        case WM_LBUTTONUP: {
            if (vol_dragging_) {
                const float y = to_dip(GET_Y_LPARAM(lp), dpi_);
                vol_dragging_ = false;
                if (GetCapture() == hwnd_) ReleaseCapture();
                if (on_set_volume) on_set_volume(volume_from_y(y));
                render();
                return 0;
            }
            if (scrubbing_) {
                const float x = to_dip(GET_X_LPARAM(lp), dpi_);
                const double frac = fraction_from_x(x);
                finish_scrubbing(true);
                if (on_seek_fraction) on_seek_fraction(frac, ScrubPhase::Commit);
                render();
            }
            return 0;
        }
        case WM_CAPTURECHANGED: {
            if (vol_dragging_) {
                vol_dragging_ = false;
                if (window_shown_) render();
            }
            if (scrubbing_) {
                finish_scrubbing(false);
                if (window_shown_) render();
            }
            return 0;
        }
        case WM_RBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ClientToScreen(hwnd_, &pt);
            if (on_context_menu) on_context_menu(pt);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            const float wheel_step = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 48.0f : -48.0f;
            if (active_popup_ != ActivePopupMenu::None && pt_in_rect(popup_rect_, cursor_dip_.x, cursor_dip_.y)) {
                popup_scroll_y_ = std::max(0.0f, popup_scroll_y_ - wheel_step);
                if (window_shown_) render();
                return 0;
            }
            if (playlist_open_ && pt_in_rect(playlist_panel_rect_, cursor_dip_.x, cursor_dip_.y)) {
                playlist_scroll_y_ = std::max(0.0f, playlist_scroll_y_ - wheel_step);
                if (window_shown_) render();
                return 0;
            }
            if (owner_hwnd_) {
                return SendMessageW(owner_hwnd_, msg, wp, lp);
            }
            break;
        }
        case WM_DROPFILES:
        case WM_KEYDOWN: {
            if (owner_hwnd_) {
                return SendMessageW(owner_hwnd_, msg, wp, lp);
            }
            break;
        }
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}
