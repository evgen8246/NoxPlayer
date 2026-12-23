#include "overlay_window.hpp"
#include "window_appearance.hpp"

#include <algorithm>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kOverlayClassName[] = L"MiniPlayerOverlayWindowClass";

} // namespace

OverlayWindow::~OverlayWindow() {
    destroy();
}

bool OverlayWindow::create(HINSTANCE hInstance, HWND owner_hwnd) {
    owner_hwnd_ = owner_hwnd;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = &OverlayWindow::wnd_proc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kOverlayClassName;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_ACCEPTFILES | WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        kOverlayClassName,
        L"",
        WS_POPUP,
        0, 0, 100, 100,
        owner_hwnd_,
        nullptr,
        hInstance,
        this
    );
    if (!hwnd_) return false;

    SetLayeredWindowAttributes(hwnd_, 0, 255, LWA_ALPHA);
    dpi_ = static_cast<float>(GetDpiForWindow(hwnd_));
    if (dpi_ <= 0.0f) dpi_ = 96.0f;

    return true;
}

void OverlayWindow::ensure_factories() {
    if (!d2d_factory_) {
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &d2d_factory_);
    }
    if (!dwrite_factory_) {
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), &dwrite_factory_);
    }
    if (dwrite_factory_ && !text_format_) {
        dwrite_factory_->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14.0f, L"ru-RU", &text_format_);
        dwrite_factory_->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"ru-RU", &title_format_);
        dwrite_factory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 18.0f, L"ru-RU", &brand_format_);
        if (brand_format_) {
            brand_format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            brand_format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        }
        dwrite_factory_->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"ru-RU", &badge_format_);
        dwrite_factory_->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"ru-RU", &osd_format_);
        if (badge_format_) {
            badge_format_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            badge_format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        if (osd_format_) {
            osd_format_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            osd_format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }
}

void OverlayWindow::finish_graphics() {
    if (!device_worker_.joinable()) return;
    device_worker_.join();
    d3d_device_ = std::move(prepared_device_);
    ensure_factories();

    sync_bounds_to_owner();
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    window_shown_ = true;
    render();
}

void OverlayWindow::destroy() {
    if (device_worker_.joinable()) device_worker_.join();
    prepared_device_.Reset();
    stop_popup_timer();
    if (hwnd_) {
        KillTimer(hwnd_, kTimerOsdHide);
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    release_device_resources();
    window_shown_ = false;
}

void OverlayWindow::sync_bounds_to_owner() {
    if (!hwnd_ || !owner_hwnd_) return;
    RECT rc{};
    GetClientRect(owner_hwnd_, &rc);
    POINT tl{rc.left, rc.top};
    POINT br{rc.right, rc.bottom};
    ClientToScreen(owner_hwnd_, &tl);
    ClientToScreen(owner_hwnd_, &br);

    const int w = std::max(1, static_cast<int>(br.x - tl.x));
    const int h = std::max(1, static_cast<int>(br.y - tl.y));
    const bool resized = static_cast<UINT>(w) != pixel_w_ || static_cast<UINT>(h) != pixel_h_;
    SetWindowPos(hwnd_, HWND_TOP, tl.x, tl.y, w, h, SWP_NOACTIVATE);
    set_window_corners(hwnd_, fullscreen_ || IsZoomed(owner_hwnd_) ? 0 : kPlayerCornerRadiusDip);
    if (!window_shown_) {
        // Keep input hit testing valid even while the GPU driver is loading.
        layout_hud_geometry(w * 96.0f / dpi_, h * 96.0f / dpi_);
    }
    resize_swap_chain(static_cast<UINT>(w), static_cast<UINT>(h));
    if (window_shown_ && resized) render();
}

void OverlayWindow::set_dpi(float dpi) {
    if (dpi <= 0.0f || std::abs(dpi - dpi_) < 0.5f) return;
    dpi_ = dpi;
    invalidate_visual_cache();
    if (d2d_context_) {
        d2d_context_->SetDpi(dpi_, dpi_);
    }
    if (window_shown_) render();
}

void OverlayWindow::update_state(bool fullscreen, bool maximized, bool pip) {
    fullscreen_ = fullscreen;
    maximized_ = maximized;
    pip_ = pip;
    if (pip_) {
        set_popup_menu(ActivePopupMenu::None);
    }
    if (window_shown_ && (hud_visible_ || osd_visible_ || playlist_open_)) {
        // Several mpv updates can arrive together on open. Let Windows merge
        // them into one paint instead of waiting for Present on every update.
        InvalidateRect(hwnd_, nullptr, FALSE);
    }
}

void OverlayWindow::set_hud_visible(bool visible) {
    hud_visible_ = visible;
    hud_alpha_ = visible ? 1.0f : 0.0f;
    if (!visible) {
        vol_hovered_ = false;
        vol_dragging_ = false;
        set_popup_menu(ActivePopupMenu::None);
        clear_preview_thumbnail();
    }
    if (window_shown_) render();
}

void OverlayWindow::set_home(bool visible) {
    if (hwnd_) KillTimer(hwnd_, kTimerVideoClick);
    home = visible;
    if (!home) return;
    active_popup_ = ActivePopupMenu::None;
    target_popup_ = ActivePopupMenu::None;
    popup_anim_progress_ = 0.0f;
    popup_scroll_y_ = 0.0f;
    popup_rows_.clear();
    hovered_popup_row_ = -1;
}

void OverlayWindow::set_playlist_open(bool open) {
    if (playlist_open_ == open) return;
    playlist_open_ = open;
    if (playlist_open_) {
        hud_visible_ = true;
        hud_alpha_ = 1.0f;
    }
    if (!popup_timer_active_ && hwnd_) {
        SetTimer(hwnd_, kTimerPopupAnim, kPopupAnimMs, nullptr);
        popup_timer_active_ = true;
    }
    if (window_shown_) render();
}

void OverlayWindow::toggle_playlist() {
    set_playlist_open(!playlist_open_);
}

bool OverlayWindow::is_cursor_over_controls() const {
    if (!hud_visible_) return false;
    const float x = cursor_dip_.x;
    const float y = cursor_dip_.y;
    if (pt_in_rect(play_capsule_rect_, x, y) ||
        pt_in_rect(scrub_capsule_rect_, x, y) ||
        pt_in_rect(ctl_capsule_rect_, x, y) ||
        pt_in_rect(pip_close_btn_rect_, x, y) ||
        ((vol_hovered_ || vol_dragging_) && pt_in_rect(vol_popover_rect_, x, y)) ||
        pt_in_rect(top_bar_rect_, x, y)) {
        return true;
    }
    if (active_popup_ != ActivePopupMenu::None && pt_in_rect(popup_rect_, x, y)) {
        return true;
    }
    if (playlist_anim_progress_ > 0.05f && pt_in_rect(playlist_panel_rect_, x, y)) {
        return true;
    }
    return false;
}

void OverlayWindow::show_osd(const std::wstring& text, UINT duration_ms) {
    osd_text_ = text;
    osd_visible_ = !text.empty();
    if (hwnd_) {
        KillTimer(hwnd_, kTimerOsdHide);
        if (osd_visible_) {
            SetTimer(hwnd_, kTimerOsdHide, duration_ms, nullptr);
        }
    }
    if (window_shown_) render();
}

void OverlayWindow::clear_preview_thumbnail() {
    preview_bitmap_.Reset();
    preview_frame_.reset();
}

void OverlayWindow::invalidate_visual_cache() {
    clear_preview_thumbnail();
    app_icon_bitmap_.Reset();
    elapsed_text_.clear();
    elapsed_layout_.Reset();
    remain_text_.clear();
    remain_layout_.Reset();
    hover_label_text_.clear();
    hover_label_layout_.Reset();
    tooltip_text_ = nullptr;
    tooltip_layout_.Reset();
}

void OverlayWindow::finish_scrubbing(bool release_capture) {
    if (!scrubbing_) return;
    scrubbing_ = false;
    if (release_capture && GetCapture() == hwnd_) {
        ReleaseCapture();
    }
    clear_preview_thumbnail();
    if (!popup_timer_active_ && hwnd_) {
        SetTimer(hwnd_, kTimerPopupAnim, kPopupAnimMs, nullptr);
        popup_timer_active_ = true;
    }
}

void OverlayWindow::cancel_drag() {
    finish_scrubbing(true);
}

void OverlayWindow::refresh_preview_thumbnail() {
    if (!hud_visible_ || (!scrubbing_ && !progress_hovered_) ||
        state_.duration <= 0.0 || !on_request_thumbnail) return;
    const double fraction = scrubbing_ ? scrub_fraction_ : hover_fraction_;
    on_request_thumbnail(fraction * state_.duration);
    if (window_shown_) render();
}

void OverlayWindow::set_preview_thumbnail(ThumbFramePtr frame) {
    if (frame == preview_frame_) return;
    clear_preview_thumbnail();
    if (!d2d_context_ || !frame || frame->width <= 0 || frame->height <= 0 ||
        frame->width > 1024 || frame->height > 1024) return;

    const UINT32 row_pitch = static_cast<UINT32>(frame->width) * 4;
    if (frame->bgra.size() < static_cast<size_t>(row_pitch) * frame->height) return;
    const auto props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi_, dpi_
    );

    ComPtr<ID2D1Bitmap1> bitmap;
    if (FAILED(d2d_context_->CreateBitmap(
            D2D1::SizeU(frame->width, frame->height), frame->bgra.data(),
            row_pitch, &props, &bitmap))) return;
    preview_bitmap_ = std::move(bitmap);
    preview_aspect_ = static_cast<float>(frame->width) / static_cast<float>(frame->height);
    preview_frame_ = std::move(frame);
}

void OverlayWindow::set_popup_menu(ActivePopupMenu menu) {
    target_popup_ = (target_popup_ == menu) ? ActivePopupMenu::None : menu;
    if (target_popup_ != ActivePopupMenu::None) {
        active_popup_ = target_popup_;
        hovered_popup_row_ = -1;
    }

    if (!popup_timer_active_ && hwnd_) {
        SetTimer(hwnd_, kTimerPopupAnim, kPopupAnimMs, nullptr);
        popup_timer_active_ = true;
    }
    if (window_shown_) render();
}

void OverlayWindow::stop_popup_timer() {
    if (popup_timer_active_ && hwnd_) {
        KillTimer(hwnd_, kTimerPopupAnim);
    }
    popup_timer_active_ = false;
}

void OverlayWindow::step_popup_animation() {
    constexpr float kStep = 0.22f;
    bool changed = false;

    const float target_popup = (target_popup_ != ActivePopupMenu::None) ? 1.0f : 0.0f;
    if (std::abs(popup_anim_progress_ - target_popup) > 0.001f) {
        popup_anim_progress_ += (popup_anim_progress_ < target_popup)
            ? std::min(kStep, target_popup - popup_anim_progress_)
            : -std::min(kStep, popup_anim_progress_ - target_popup);
        changed = true;
    }

    const float target_thumb = scrubbing_ ? 1.0f : 0.0f;
    if (std::abs(scrub_thumb_expand_ - target_thumb) > 0.001f) {
        scrub_thumb_expand_ += (scrub_thumb_expand_ < target_thumb)
            ? std::min(0.28f, target_thumb - scrub_thumb_expand_)
            : -std::min(0.28f, scrub_thumb_expand_ - target_thumb);
        changed = true;
    }

    const float target_pl = playlist_open_ ? 1.0f : 0.0f;
    if (std::abs(playlist_anim_progress_ - target_pl) > 0.001f) {
        playlist_anim_progress_ += (playlist_anim_progress_ < target_pl)
            ? std::min(0.20f, target_pl - playlist_anim_progress_)
            : -std::min(0.20f, playlist_anim_progress_ - target_pl);
        changed = true;
    }

    if (popup_anim_progress_ <= 0.001f && target_popup_ == ActivePopupMenu::None) {
        active_popup_ = ActivePopupMenu::None;
        popup_rows_.clear();
        hovered_popup_row_ = -1;
    }

    const bool still_animating =
        std::abs(popup_anim_progress_ - target_popup) > 0.001f ||
        std::abs(scrub_thumb_expand_ - target_thumb) > 0.001f ||
        std::abs(playlist_anim_progress_ - target_pl) > 0.001f;

    if (!still_animating) {
        stop_popup_timer();
    }

    if (changed && window_shown_) {
        render();
    }
}


RECT OverlayWindow::url_anchor(bool home_button) const {
    const auto& rect = home_button ? home_url_ : url_btn_rect_;
    POINT origin{};
    if (rect.right <= rect.left || !ClientToScreen(hwnd_, &origin)) return {};
    const float scale = dpi_ / 96.f;
    return {origin.x + static_cast<LONG>(rect.left * scale),
            origin.y + static_cast<LONG>(rect.top * scale),
            origin.x + static_cast<LONG>(rect.right * scale),
            origin.y + static_cast<LONG>(rect.bottom * scale)};
}
