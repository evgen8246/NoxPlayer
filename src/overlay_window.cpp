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
        dwrite_factory_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, design_theme::hud_font, L"ru-RU", &hud_format_);
        dwrite_factory_->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"ru-RU", &osd_format_);
        if (badge_format_) {
            badge_format_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            badge_format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        if (hud_format_) {
            hud_format_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            hud_format_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            hud_format_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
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
    home_loader_.shutdown();
    if (device_worker_.joinable()) device_worker_.join();
    prepared_device_.Reset();
    if (hwnd_) {
        KillTimer(hwnd_, kTimerOsdHide);
        DestroyWindow(hwnd_);
    }
    hwnd_ = nullptr;
    release_device_resources();
    window_shown_ = false;
}

void OverlayWindow::sync_bounds_to_owner() {
    if (!hwnd_ || !owner_hwnd_ || IsIconic(owner_hwnd_)) return;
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
    set_window_corners(hwnd_, !fullscreen_ && !IsZoomed(owner_hwnd_));
    if (!window_shown_) {
        // Keep input hit testing valid even while the GPU driver is loading.
        layout_hud(w * 96.0f / dpi_, h * 96.0f / dpi_);
        pixel_w_ = static_cast<UINT>(w);
        pixel_h_ = static_cast<UINT>(h);
        return;
    }
    // ResizeBuffers can dispatch messages too. Run it inside the frame guard.
    frame_.queue_size(resized ? static_cast<UINT>(w) : 0, resized ? static_cast<UINT>(h) : 0);
    if (resized) render();
}

void OverlayWindow::set_dpi(float dpi) {
    if (dpi <= 0.0f) return;
    if (!window_shown_) {
        dpi_ = dpi;
        return;
    }
    const bool changed = std::abs(dpi - dpi_) >= 0.5f;
    frame_.queue_dpi(changed ? dpi : 0.0f);
    if (changed) render();
}

void OverlayWindow::apply_dpi(float dpi) {
    dpi_ = dpi;
    invalidate_visual_cache();
    if (d2d_context_) {
        // Bitmaps carry the DPI they were created with.
        release_window_bitmaps();
        video_frame_.Reset();
        stop_backdrop();
        d2d_context_->SetDpi(dpi_, dpi_);
        if (swap_chain_ && !attach_back_buffer()) release_device_resources();
    }
}

void OverlayWindow::update_state(bool fullscreen, bool maximized, bool pip) {
    fullscreen_ = fullscreen;
    maximized_ = maximized;
    if (pip != pip_) dismiss_volume();
    const bool entered_pip = pip && !pip_;
    pip_ = pip;
    // Only on entry: playback updates arrive many times a second and must not
    // close a menu the user has just opened in the mini window.
    if (entered_pip) {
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
    if (!visible) {
        dismiss_volume();
        set_popup_menu(ActivePopupMenu::None);
        clear_preview_thumbnail();
    }
    if (window_shown_) render();
}

void OverlayWindow::set_home(bool visible) {
    if (hwnd_) KillTimer(hwnd_, kTimerVideoClick);
    if (home_ != visible) {
        home_ = visible;
        if (visible) request_home_frames();
        else home_loader_.cancel();
    }
    if (!home_) return;
    dismiss_volume();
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
    }
    start_animation();
    if (window_shown_) render();
}

void OverlayWindow::toggle_playlist() {
    set_playlist_open(!playlist_open_);
}

bool OverlayWindow::is_cursor_over_controls() const {
    if (!hud_visible_) return false;
    const float x = cursor_dip_.x;
    const float y = cursor_dip_.y;
    if (pt_in_rect(hud_.play_capsule, x, y) ||
        pt_in_rect(hud_.scrub_capsule, x, y) ||
        pt_in_rect(hud_.ctl_capsule, x, y) ||
        pt_in_rect(hud_.pip_close_btn, x, y) ||
        volume_.dragging() || (volume_.visible() && volume_.hover_at(hud_, x, y)) ||
        pt_in_rect(hud_.top_bar, x, y)) {
        return true;
    }
    if (active_popup_ != ActivePopupMenu::None && pt_in_rect(popup_layout_.hit_panel, x, y)) {
        return true;
    }
    if (playlist_anim_progress_ > 0.05f && pt_in_rect(playlist_layout_.panel, x, y)) {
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
    start_animation();
}

void OverlayWindow::refresh_preview_thumbnail() {
    if (!hud_visible_ || (!scrubbing_ && !progress_hovered_) ||
        state_.duration <= 0.0 || !on_request_thumbnail) return;
    request_thumbnail_at(scrubbing_ ? scrub_fraction_ : hover_fraction_);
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
        dismiss_volume();
        active_popup_ = target_popup_;
        hovered_popup_row_ = -1;
    }

    start_animation();
    if (window_shown_) render();
}

// render() advances the animation and asks for the next frame itself, so the
// frames follow the display refresh instead of the coarse WM_TIMER.
void OverlayWindow::start_animation() {
    if (animating_) return;
    animating_ = true;
    animation_time_.reset();
    if (window_shown_) InvalidateRect(hwnd_, nullptr, FALSE);
}

void OverlayWindow::step_animation() {
    if (!animating_) return;
    using Ms = std::chrono::duration<float, std::milli>;
    // A late frame slows the motion down instead of making it jump.
    constexpr float kFirstFrameMs = 8.0f;
    constexpr float kMaxFrameMs = 34.0f;
    const auto now = std::chrono::steady_clock::now();
    const float elapsed = animation_time_
        ? std::min(Ms(now - *animation_time_).count(), kMaxFrameMs) : kFirstFrameMs;
    animation_time_ = now;

    struct Transition {
        float& value;
        float target;
        float duration_ms;
    };
    const Transition transitions[] = {
        {popup_anim_progress_, target_popup_ != ActivePopupMenu::None ? 1.0f : 0.0f, 80.0f},
        {scrub_thumb_expand_, scrubbing_ ? 1.0f : 0.0f, 64.0f},
        {playlist_anim_progress_, playlist_open_ ? 1.0f : 0.0f, 240.0f},
    };
    animating_ = false;
    for (const auto& [value, target, duration_ms] : transitions) {
        const float step = elapsed / duration_ms;
        value += std::clamp(target - value, -step, step);
        if (std::abs(value - target) <= 0.001f) value = target;
        else animating_ = true;
    }

    if (popup_anim_progress_ <= 0.0f && target_popup_ == ActivePopupMenu::None) {
        active_popup_ = ActivePopupMenu::None;
        popup_rows_.clear();
        hovered_popup_row_ = -1;
    }
}

RECT OverlayWindow::url_anchor(bool home_button) const {
    const auto& rect = home_button ? home_layout_.url : hud_.url_btn;
    POINT origin{};
    if (rect.right <= rect.left || !ClientToScreen(hwnd_, &origin)) return {};
    const float scale = dpi_ / 96.f;
    return {origin.x + static_cast<LONG>(rect.left * scale),
            origin.y + static_cast<LONG>(rect.top * scale),
            origin.x + static_cast<LONG>(rect.right * scale),
            origin.y + static_cast<LONG>(rect.bottom * scale)};
}
