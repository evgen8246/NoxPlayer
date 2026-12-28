#include "overlay_window.hpp"

#include <windowsx.h>

#include <algorithm>
#include <cmath>

namespace {
inline float to_dip(int px, float dpi) {
    return dpi > 0.0f ? static_cast<float>(px) * 96.0f / dpi : static_cast<float>(px);
}
LPCWSTR resize_cursor(int hit) {
    switch (hit) {
        case HTLEFT:
        case HTRIGHT:       return IDC_SIZEWE;
        case HTTOP:
        case HTBOTTOM:      return IDC_SIZENS;
        case HTTOPLEFT:
        case HTBOTTOMRIGHT: return IDC_SIZENWSE;
        case HTTOPRIGHT:
        case HTBOTTOMLEFT:  return IDC_SIZENESW;
        default:            return IDC_ARROW;
    }
}
} // namespace

D2D1_POINT_2F OverlayWindow::client_dip(LPARAM lp) const {
    return {to_dip(GET_X_LPARAM(lp), dpi_), to_dip(GET_Y_LPARAM(lp), dpi_)};
}

void OverlayWindow::request_thumbnail_at(double fraction) {
    if (on_request_thumbnail && state_.duration > 0.0) {
        on_request_thumbnail(fraction * state_.duration);
    }
}

// Hand the gesture to the owner as a caption drag or a border resize.
void OverlayWindow::drag_owner(int hit) {
    ReleaseCapture();
    POINT cursor{};
    GetCursorPos(&cursor);
    SendMessageW(owner_hwnd_, WM_NCLBUTTONDOWN, static_cast<WPARAM>(hit),
                 MAKELPARAM(cursor.x, cursor.y));
}

bool OverlayWindow::over_scrubber(float x, float y) const {
    return pt_in_rect({track_rect_.left - 8.0f, hud_.scrub_capsule.top + 6.0f,
                       track_rect_.right + 8.0f, hud_.scrub_capsule.bottom - 6.0f}, x, y);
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
        case PopupAction::Upscaler:
            if (on_select_upscaler) on_select_upscaler(static_cast<int>(row.track_id));
            break;
        case PopupAction::Quality:
            if (on_select_quality) on_select_quality(static_cast<size_t>(row.track_id));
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
    const float h = hud_.vol_track.bottom - hud_.vol_track.top;
    if (h <= 1.0f) return 100.0;
    const double frac = std::clamp(static_cast<double>(hud_.vol_track.bottom - dip_y) / static_cast<double>(h), 0.0, 1.0);
    return frac * 150.0;
}

bool OverlayWindow::over_volume_area(float dip_x, float dip_y) const {
    if (home_ || active_popup_ != ActivePopupMenu::None) return false;
    if (pt_in_rect(hud_.vol_btn, dip_x, dip_y)) return true;
    if (vol_hovered_ || vol_dragging_) {
        const D2D1_RECT_F bridge{
            hud_.vol_popover.left - 4.0f,
            hud_.vol_popover.top - 4.0f,
            hud_.vol_popover.right + 4.0f,
            hud_.vol_btn.bottom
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
    if (pt_in_rect(hud_.playlist_btn, x, y)) return 1;
    if (pt_in_rect(hud_.url_btn, x, y)) return 2;
    if (pt_in_rect(hud_.settings_btn, x, y)) return 3;
    for (int i = 0; i < 3; ++i) {
        if (pt_in_rect(hud_.win_buttons[i], x, y)) return 4 + i;
    }
    if (home_) {
        if (pt_in_rect(home_layout_.url, x, y)) return 20;
        if (pt_in_rect(home_layout_.file, x, y)) return 21;
        if (pt_in_rect(home_layout_.drop, x, y)) return 22;
        if (auto index = home_card_at(x, y)) return 30 + static_cast<int>(*index);
        return 0;
    }
    if (playlist_open_) {
        if (pt_in_rect(playlist_add_btn_rect_, x, y)) return 50;
        if (pt_in_rect(playlist_clear_btn_rect_, x, y)) return 51;
        if (const auto row = playlist_row_at(x, y)) return 1000 + static_cast<int>(*row);
    }
    if (pt_in_rect(hud_.play_capsule, x, y)) return 60;
    if (pt_in_rect(hud_.speed_chip, x, y)) return 61;
    if (pt_in_rect(hud_.av_btn, x, y)) return 62;
    if (pt_in_rect(hud_.ai_btn, x, y)) return 66;
    if (pt_in_rect(hud_.vol_btn, x, y)) return 63;
    if (pt_in_rect(hud_.fs_btn, x, y)) return 64;
    if (pt_in_rect(hud_.pip_close_btn, x, y)) return 65;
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
        if (self && msg == WM_NCDESTROY) {
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
            self->hwnd_ = nullptr;
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
    }
    if (self) return self->handle_message(msg, wp, lp);
    return DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT OverlayWindow::handle_message(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case kMsgHomeFrames:
            if (is_home()) {
                for (auto& frame : home_loader_.take_ready())
                    home_frames_.push_back({std::move(frame.path), std::move(frame.pixels)});
                render();
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT paint{};
            BeginPaint(hwnd_, &paint);
            EndPaint(hwnd_, &paint);
            if (window_shown_ && !IsIconic(owner_hwnd_)) render();
            return 0;
        }
        case WM_TIMER:
            if (on_timer(wp)) return 0;
            break;
        case WM_MOUSEMOVE:
            on_mouse_move(client_dip(lp));
            return 0;
        case WM_MOUSELEAVE:
            on_mouse_leave();
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && set_resize_cursor()) return TRUE;
            break;
        case WM_LBUTTONDBLCLK:
            if (on_double_click(client_dip(lp))) return 0;
            [[fallthrough]];
        case WM_LBUTTONDOWN:
            on_button_down(client_dip(lp));
            return 0;
        case WM_LBUTTONUP:
            on_button_up(client_dip(lp));
            return 0;
        case WM_CAPTURECHANGED:
            on_capture_lost();
            return 0;
        case WM_RBUTTONUP: {
            POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
            ClientToScreen(hwnd_, &pt);
            if (on_context_menu) on_context_menu(pt);
            return 0;
        }
        case WM_MOUSEWHEEL:
            if (scroll_under_cursor(wp)) return 0;
            if (owner_hwnd_) return SendMessageW(owner_hwnd_, msg, wp, lp);
            break;
        case WM_DROPFILES:
        case WM_KEYDOWN:
            if (owner_hwnd_) return SendMessageW(owner_hwnd_, msg, wp, lp);
            break;
        default:
            break;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}

bool OverlayWindow::on_timer(UINT_PTR timer) {
    switch (timer) {
        case kTimerVideoClick:
            KillTimer(hwnd_, kTimerVideoClick);
            if (!home_ && IsWindowEnabled(hwnd_) && on_toggle_play) on_toggle_play();
            return true;
        case kTimerBackdrop:
            KillTimer(hwnd_, kTimerBackdrop);
            if (window_shown_) render();
            return true;
        case kTimerOsdHide:
            KillTimer(hwnd_, kTimerOsdHide);
            osd_visible_ = false;
            if (window_shown_) render();
            return true;
        default:
            return false;
    }
}

int OverlayWindow::popup_row_at(float x, float y) const {
    for (int i = 0; i < static_cast<int>(popup_rows_.size()); ++i) {
        if (pt_in_rect(popup_rows_[i].rect, x, y)) return i;
    }
    return -1;
}

void OverlayWindow::on_mouse_move(D2D1_POINT_2F point) {
    const auto [x, y] = point;
    bool needs_render = hover_target_id(cursor_dip_.x, cursor_dip_.y) != hover_target_id(x, y);
    cursor_dip_ = point;

    if (pip_drag_origin_) {
        POINT cursor{};
        if (pip_ && owner_hwnd_ && GetCursorPos(&cursor) &&
            (std::abs(cursor.x - pip_drag_origin_->x) >= GetSystemMetrics(SM_CXDRAG) ||
             std::abs(cursor.y - pip_drag_origin_->y) >= GetSystemMetrics(SM_CYDRAG))) {
            pip_drag_origin_.reset();
            KillTimer(hwnd_, kTimerVideoClick);
            drag_owner(HTCAPTION);
            return;
        }
    }

    if (!tracking_mouse_) {
        TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
        TrackMouseEvent(&tme);
        tracking_mouse_ = true;
    }
    if (on_pointer_move) on_pointer_move();

    const bool was_progress_hovered = progress_hovered_;
    const bool was_vol_hovered = vol_hovered_;
    progress_hovered_ = !home_ && over_scrubber(x, y);
    vol_hovered_ = over_volume_area(x, y);
    needs_render |= was_progress_hovered != progress_hovered_ || was_vol_hovered != vol_hovered_;

    if (vol_dragging_) {
        needs_render = true;
        if (on_set_volume) on_set_volume(volume_from_y(y));
    } else if (scrubbing_) {
        scrub_fraction_ = fraction_from_x(x);
        hover_x_dip_ = x;
        needs_render = true;
        if (on_seek_fraction) on_seek_fraction(scrub_fraction_, ScrubPhase::Drag);
        request_thumbnail_at(scrub_fraction_);
    } else if (progress_hovered_) {
        hover_fraction_ = fraction_from_x(x);
        hover_x_dip_ = x;
        needs_render = true;
        request_thumbnail_at(hover_fraction_);
    } else if (was_progress_hovered) {
        clear_preview_thumbnail();
    }

    if (active_popup_ != ActivePopupMenu::None) {
        const int hovered = popup_row_at(x, y);
        needs_render |= hovered_popup_row_ != hovered;
        hovered_popup_row_ = hovered;
    }

    if (needs_render && window_shown_) render();
}

void OverlayWindow::on_mouse_leave() {
    tracking_mouse_ = false;
    const bool needs_render =
        hover_target_id(cursor_dip_.x, cursor_dip_.y) != 0 ||
        progress_hovered_ || vol_hovered_ || hovered_popup_row_ != -1;
    cursor_dip_ = {-1000.0f, -1000.0f};
    progress_hovered_ = false;
    if (!vol_dragging_) vol_hovered_ = false;
    hovered_popup_row_ = -1;
    if (!scrubbing_) clear_preview_thumbnail();
    if (needs_render && window_shown_) render();
}

bool OverlayWindow::set_resize_cursor() const {
    POINT pt{};
    if (!owner_hwnd_ || dpi_ <= 0.0f || !GetCursorPos(&pt) || !ScreenToClient(hwnd_, &pt)) return false;
    const int hit = hit_test_resize_border(to_dip(pt.x, dpi_), to_dip(pt.y, dpi_));
    if (hit == HTNOWHERE) return false;
    SetCursor(LoadCursorW(nullptr, resize_cursor(hit)));
    return true;
}

// Returns false when the second click should behave like an ordinary press.
bool OverlayWindow::on_double_click(D2D1_POINT_2F point) {
    cursor_dip_ = point;
    if (home_ || is_cursor_over_controls() || hit_test_resize_border(point.x, point.y) != HTNOWHERE) {
        return false;
    }
    KillTimer(hwnd_, kTimerVideoClick);
    const auto& toggle = pip_ ? on_exit_pip : on_toggle_fullscreen;
    if (toggle) toggle();
    if (on_user_activity) on_user_activity();
    return true;
}

// Order matters: whatever is drawn on top gets the click first.
void OverlayWindow::on_button_down(D2D1_POINT_2F point) {
    const auto [x, y] = point;
    cursor_dip_ = point;
    if (on_user_activity) on_user_activity();

    if (owner_hwnd_) {
        const int resize_hit = hit_test_resize_border(x, y);
        if (resize_hit != HTNOWHERE) {
            drag_owner(resize_hit);
            return;
        }
    }
    if (click_playlist(x, y) || click_popup(x, y) || click_volume_popover(x, y)) return;

    // A click outside an open menu closes it and still reaches what is below.
    if (active_popup_ != ActivePopupMenu::None &&
        !pt_in_rect(hud_.speed_chip, x, y) && !pt_in_rect(hud_.av_btn, x, y) &&
        !pt_in_rect(hud_.ai_btn, x, y)) {
        set_popup_menu(ActivePopupMenu::None);
    }

    if (click_top_bar_button(x, y)) return;
    if (home_) {
        click_home(x, y);
        return;
    }
    if (click_controls(x, y)) return;

    if (over_scrubber(x, y)) {
        begin_scrubbing(x);
        return;
    }
    if (pt_in_rect(hud_.top_bar, x, y) && owner_hwnd_) {
        drag_owner(HTCAPTION);
        return;
    }
    if (pip_ && owner_hwnd_) {
        POINT cursor{};
        if (GetCursorPos(&cursor)) {
            SetCapture(hwnd_);
            if (GetCapture() == hwnd_) {
                pip_drag_origin_ = cursor;
                return;
            }
        }
    }
    schedule_video_click();
}

void OverlayWindow::schedule_video_click() {
    // Windows sends the second press as WM_LBUTTONDBLCLK. Wait long
    // enough to distinguish a pause click from a fullscreen gesture.
    if (!SetTimer(hwnd_, kTimerVideoClick, GetDoubleClickTime(), nullptr) && on_toggle_play)
        on_toggle_play();
}

bool OverlayWindow::click_playlist(float x, float y) {
    if (!playlist_open_ || !pt_in_rect(playlist_panel_rect_, x, y)) return false;
    if (pt_in_rect(playlist_add_btn_rect_, x, y)) {
        if (on_add_playlist_files) on_add_playlist_files();
    } else if (pt_in_rect(playlist_clear_btn_rect_, x, y)) {
        if (on_clear_playlist) on_clear_playlist();
    } else if (const auto row = playlist_row_at(x, y); row && on_select_playlist_item) {
        on_select_playlist_item(*row);
    }
    return true;
}

bool OverlayWindow::click_popup(float x, float y) {
    if (active_popup_ == ActivePopupMenu::None || !pt_in_rect(popup_rect_, x, y)) return false;
    if (const int row = popup_row_at(x, y); row >= 0) activate_popup_row(popup_rows_[row]);
    return true;
}

bool OverlayWindow::click_volume_popover(float x, float y) {
    if ((!vol_hovered_ && !vol_dragging_) || !pt_in_rect(hud_.vol_popover, x, y)) return false;
    vol_dragging_ = true;
    SetCapture(hwnd_);
    if (on_set_volume) on_set_volume(volume_from_y(y));
    render();
    return true;
}

bool OverlayWindow::click_top_bar_button(float x, float y) {
    if (pt_in_rect(hud_.playlist_btn, x, y)) {
        toggle_playlist();
    } else if (pt_in_rect(hud_.settings_btn, x, y)) {
        if (on_open_settings) on_open_settings();
    } else if (pt_in_rect(hud_.url_btn, x, y)) {
        if (on_open_url) on_open_url(false);
    } else if (pt_in_rect(hud_.win_buttons[0], x, y)) {
        if (on_minimize) on_minimize();
    } else if (pt_in_rect(hud_.win_buttons[1], x, y)) {
        if (on_maximize_restore) on_maximize_restore();
    } else if (pt_in_rect(hud_.win_buttons[2], x, y)) {
        if (on_close) on_close();
    } else {
        return false;
    }
    return true;
}

void OverlayWindow::click_home(float x, float y) {
    if (pt_in_rect(home_layout_.url, x, y)) {
        if (on_open_url) on_open_url(true);
        return;
    }
    if (pt_in_rect(home_layout_.file, x, y) || pt_in_rect(home_layout_.drop, x, y)) {
        if (on_open_file) on_open_file();
        return;
    }
    if (auto index = home_card_at(x, y)) {
        if (on_recent) on_recent(recent_.items()[*index].path);
        return;
    }
    if (owner_hwnd_) drag_owner(HTCAPTION);
}

std::optional<size_t> OverlayWindow::home_card_at(float x, float y) const {
    for (size_t i = 0; i < recent_.items().size() && i < std::size(home_layout_.cards); ++i) {
        if (pt_in_rect(home_layout_.cards[i].bounds, x, y)) return i;
    }
    return std::nullopt;
}

bool OverlayWindow::click_controls(float x, float y) {
    if (pip_ && pt_in_rect(hud_.pip_close_btn, x, y)) {
        if (on_close_pip) on_close_pip();
    } else if (pt_in_rect(hud_.play_capsule, x, y)) {
        if (on_toggle_play) on_toggle_play();
    } else if (pt_in_rect(hud_.speed_chip, x, y)) {
        set_popup_menu(ActivePopupMenu::Speed);
    } else if (pt_in_rect(hud_.av_btn, x, y)) {
        set_popup_menu(ActivePopupMenu::AudioSubtitles);
    } else if (pt_in_rect(hud_.ai_btn, x, y)) {
        set_popup_menu(ActivePopupMenu::Upscaler);
    } else if (pt_in_rect(hud_.vol_btn, x, y)) {
        if (on_toggle_mute) on_toggle_mute();
    } else if (pt_in_rect(hud_.fs_btn, x, y)) {
        const auto& toggle = pip_ ? on_exit_pip : on_toggle_fullscreen;
        if (toggle) toggle();
    } else {
        return false;
    }
    return true;
}

void OverlayWindow::begin_scrubbing(float x) {
    scrubbing_ = true;
    SetCapture(hwnd_);
    scrub_fraction_ = fraction_from_x(x);
    start_animation();
    if (on_seek_fraction) on_seek_fraction(scrub_fraction_, ScrubPhase::Begin);
    request_thumbnail_at(scrub_fraction_);
    render();
}

void OverlayWindow::on_button_up(D2D1_POINT_2F point) {
    if (pip_drag_origin_) {
        pip_drag_origin_.reset();
        if (GetCapture() == hwnd_) ReleaseCapture();
        if (pip_) schedule_video_click();
    } else if (vol_dragging_) {
        vol_dragging_ = false;
        if (GetCapture() == hwnd_) ReleaseCapture();
        if (on_set_volume) on_set_volume(volume_from_y(point.y));
        render();
    } else if (scrubbing_) {
        const double fraction = fraction_from_x(point.x);
        finish_scrubbing(true);
        if (on_seek_fraction) on_seek_fraction(fraction, ScrubPhase::Commit);
        render();
    }
}

void OverlayWindow::on_capture_lost() {
    pip_drag_origin_.reset();
    if (vol_dragging_) {
        vol_dragging_ = false;
        if (window_shown_) render();
    }
    if (scrubbing_) {
        finish_scrubbing(false);
        if (window_shown_) render();
    }
}

bool OverlayWindow::scroll_under_cursor(WPARAM wp) {
    const float step = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? 48.0f : -48.0f;
    float* offset = nullptr;
    if (active_popup_ != ActivePopupMenu::None && pt_in_rect(popup_rect_, cursor_dip_.x, cursor_dip_.y)) {
        offset = &popup_scroll_y_;
    } else if (playlist_open_ && pt_in_rect(playlist_panel_rect_, cursor_dip_.x, cursor_dip_.y)) {
        offset = &playlist_scroll_y_;
    } else {
        return false;
    }
    *offset = std::max(0.0f, *offset - step);
    if (window_shown_) render();
    return true;
}
