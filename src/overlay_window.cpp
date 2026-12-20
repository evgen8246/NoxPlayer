#include "overlay_window.hpp"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <format>

#include "win_util.hpp"

using Microsoft::WRL::ComPtr;

namespace {

constexpr wchar_t kOverlayClassName[] = L"MiniPlayerOverlayWindowClass";

bool pt_in_rect(const D2D1_RECT_F& r, float x, float y) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

} // namespace

OverlayWindow::~OverlayWindow() {
    destroy();
}

bool OverlayWindow::create(HINSTANCE hInstance, HWND owner_hwnd) {
    owner_hwnd_ = owner_hwnd;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &OverlayWindow::wnd_proc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kOverlayClassName;
    RegisterClassExW(&wc);

    hwnd_ = CreateWindowExW(
        WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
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

    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &d2d_factory_);
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), &dwrite_factory_);

    if (dwrite_factory_) {
        dwrite_factory_->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_NORMAL,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 14.0f, L"ru-RU", &text_format_);
        dwrite_factory_->CreateTextFormat(L"Segoe UI Variable", nullptr, DWRITE_FONT_WEIGHT_MEDIUM,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.0f, L"ru-RU", &title_format_);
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

    sync_bounds_to_owner();
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    window_shown_ = true;
    render();
    return true;
}

void OverlayWindow::destroy() {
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
    SetWindowPos(hwnd_, HWND_TOP, tl.x, tl.y, w, h, SWP_NOACTIVATE);
    resize_swap_chain(static_cast<UINT>(w), static_cast<UINT>(h));
    if (window_shown_) render();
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

void OverlayWindow::update_state(const OverlayState& st) {
    state_ = st;
    if (window_shown_ && (hud_visible_ || osd_visible_ || playlist_open_)) {
        render();
    }
}

void OverlayWindow::set_hud_visible(bool visible) {
    hud_visible_ = visible;
    hud_alpha_ = visible ? 1.0f : 0.0f;
    if (!visible) {
        set_popup_menu(ActivePopupMenu::None);
        clear_preview_thumbnail();
    }
    if (window_shown_) render();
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
        pt_in_rect(top_controls_rect_, x, y) ||
        pt_in_rect(playlist_btn_rect_, x, y)) {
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
    preview_seconds_ = -1.0;
}

void OverlayWindow::invalidate_visual_cache() {
    clear_preview_thumbnail();
    app_icon_bitmap_.Reset();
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

void OverlayWindow::set_preview_thumbnail(double seconds, int width, int height,
                                          const uint8_t* bgra, size_t size,
                                          bool redraw) {
    if (!d2d_context_ || !bgra || width <= 0 || height <= 0) {
        clear_preview_thumbnail();
        return;
    }

    const size_t row_pitch = static_cast<size_t>(width) * 4;
    if (size < row_pitch * static_cast<size_t>(height)) return;

    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi_, dpi_
    );

    ComPtr<ID2D1Bitmap1> next_bmp;
    const HRESULT hr = d2d_context_->CreateBitmap(
        D2D1::SizeU(static_cast<UINT32>(width), static_cast<UINT32>(height)),
        bgra,
        static_cast<UINT32>(row_pitch),
        &props,
        &next_bmp
    );
    if (FAILED(hr)) return;

    preview_bitmap_ = next_bmp;
    preview_seconds_ = seconds;
    preview_aspect_ = static_cast<float>(width) / static_cast<float>(height);

    if (redraw && window_shown_ && (scrubbing_ || progress_hovered_)) {
        render();
    }
}

void OverlayWindow::release_glass_brushes() {
    glass_capsule_base_.Reset();
    glass_menu_base_.Reset();
    glass_chip_active_.Reset();
    glass_hover_.Reset();
    glass_divider_.Reset();
    glass_rim_brush_.Reset();
    track_bg_brush_.Reset();
    track_fg_brush_.Reset();
    thumb_fill_brush_.Reset();
    text_white_brush_.Reset();
    text_muted_brush_.Reset();
    top_shade_brush_.Reset();
}

void OverlayWindow::release_device_resources() {
    invalidate_visual_cache();
    release_glass_brushes();
    stop_popup_timer();
    target_bitmap_.Reset();
    dcomp_visual_.Reset();
    dcomp_target_.Reset();
    dcomp_device_.Reset();
    swap_chain_.Reset();
    d2d_context_.Reset();
    d2d_device_.Reset();
    dxgi_device_.Reset();
    d3d_device_.Reset();
}

bool OverlayWindow::ensure_device_resources() {
    if (d2d_context_ && swap_chain_ && target_bitmap_) return true;
    if (!hwnd_ || !d2d_factory_) return false;

    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    auto create_device = [&](D3D_DRIVER_TYPE driver) {
        return D3D11CreateDevice(nullptr, driver, nullptr, flags,
            levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
            d3d_device_.ReleaseAndGetAddressOf(), nullptr, nullptr);
    };
    if (FAILED(create_device(D3D_DRIVER_TYPE_HARDWARE)) &&
        FAILED(create_device(D3D_DRIVER_TYPE_WARP))) {
        return false;
    }

    if (FAILED(d3d_device_.As(&dxgi_device_))) return false;
    if (FAILED(d2d_factory_->CreateDevice(dxgi_device_.Get(), &d2d_device_))) return false;
    if (FAILED(d2d_device_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2d_context_))) return false;
    d2d_context_->SetDpi(dpi_, dpi_);

    ComPtr<IDXGIFactory2> dxgi_factory;
    if (FAILED(CreateDXGIFactory2(0, IID_PPV_ARGS(&dxgi_factory)))) return false;

    DXGI_SWAP_CHAIN_DESC1 sc{};
    sc.Width = std::max<UINT>(1, pixel_w_);
    sc.Height = std::max<UINT>(1, pixel_h_);
    sc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sc.SampleDesc.Count = 1;
    sc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sc.BufferCount = 2;
    sc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    sc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;

    if (FAILED(dxgi_factory->CreateSwapChainForComposition(
            dxgi_device_.Get(), &sc, nullptr, &swap_chain_))) {
        return false;
    }

    if (FAILED(DCompositionCreateDevice(dxgi_device_.Get(), IID_PPV_ARGS(&dcomp_device_)))) return false;
    if (FAILED(dcomp_device_->CreateTargetForHwnd(hwnd_, TRUE, &dcomp_target_))) return false;
    if (FAILED(dcomp_device_->CreateVisual(&dcomp_visual_))) return false;
    dcomp_visual_->SetContent(swap_chain_.Get());
    dcomp_target_->SetRoot(dcomp_visual_.Get());
    dcomp_device_->Commit();

    ComPtr<IDXGISurface> surface;
    if (FAILED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return false;
    D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi_, dpi_
    );
    if (FAILED(d2d_context_->CreateBitmapFromDxgiSurface(surface.Get(), &bp, &target_bitmap_))) {
        return false;
    }
    d2d_context_->SetTarget(target_bitmap_.Get());
    return true;
}

void OverlayWindow::resize_swap_chain(UINT width, UINT height) {
    pixel_w_ = std::max<UINT>(1, width);
    pixel_h_ = std::max<UINT>(1, height);
    if (!swap_chain_ || !d2d_context_) return;

    d2d_context_->SetTarget(nullptr);
    target_bitmap_.Reset();

    const HRESULT hr = swap_chain_->ResizeBuffers(0, pixel_w_, pixel_h_, DXGI_FORMAT_UNKNOWN, 0);
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) {
        release_device_resources();
        return;
    }

    ComPtr<IDXGISurface> surface;
    if (SUCCEEDED(swap_chain_->GetBuffer(0, IID_PPV_ARGS(&surface)))) {
        D2D1_BITMAP_PROPERTIES1 bp = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            dpi_, dpi_
        );
        if (SUCCEEDED(d2d_context_->CreateBitmapFromDxgiSurface(surface.Get(), &bp, &target_bitmap_))) {
            d2d_context_->SetTarget(target_bitmap_.Get());
        }
    }
}

void OverlayWindow::ensure_glass_brushes() {
    if (!d2d_context_ || glass_capsule_base_) return;

    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(0.078f, 0.078f, 0.110f, 0.30f), &glass_capsule_base_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(0.071f, 0.071f, 0.094f, 0.56f), &glass_menu_base_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.22f), &glass_chip_active_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f), &glass_hover_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f), &glass_divider_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.28f), &glass_rim_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.30f), &track_bg_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f),  &track_fg_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.96f, 0.98f, 0.96f), &thumb_fill_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.92f), &text_white_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.72f), &text_muted_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.32f), &top_shade_brush_);
}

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
    playlist_btn_rect_ = D2D1::RectF(top_controls_rect_.left - 8.0f - 76.0f, 3.0f,
                                     top_controls_rect_.left - 8.0f, 25.0f);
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
    const float side_pad = std::clamp(dip_w * 0.125f, 12.0f, max_pad);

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
    if (title_format_ && text_white_brush_ && !state_.title.empty()) {
        const D2D1_RECT_F tr = D2D1::RectF(12.0f, 4.0f, playlist_btn_rect_.left - 12.0f, 24.0f);
        d2d_context_->DrawTextW(state_.title.c_str(), static_cast<UINT32>(state_.title.size()),
                                title_format_.Get(), tr, text_white_brush_.Get(),
                                D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    // Кнопка боковой панели плейлиста
    draw_glass_surface(playlist_btn_rect_, 11.0f, false, 1.0f);
    if (playlist_open_ && glass_chip_active_) {
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(playlist_btn_rect_, 11.0f, 11.0f), glass_chip_active_.Get());
    } else if (pt_in_rect(playlist_btn_rect_, cursor_dip_.x, cursor_dip_.y) && glass_hover_) {
        d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(playlist_btn_rect_, 11.0f, 11.0f), glass_hover_.Get());
    }
    if (badge_format_ && text_white_brush_) {
        const wchar_t* pl_lbl = L"Плейлист";
        d2d_context_->DrawTextW(pl_lbl, static_cast<UINT32>(wcslen(pl_lbl)),
                                badge_format_.Get(), playlist_btn_rect_, text_white_brush_.Get());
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

    const double frac = std::clamp(scrubbing_ ? scrub_fraction_ : state_.position_frac, 0.0, 1.0);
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
    draw_ic_bg(fs_btn_rect_, state_.fullscreen);

    if (badge_format_ && text_white_brush_) {
        d2d_context_->DrawTextW(L"CC", 2, badge_format_.Get(), av_btn_rect_, text_white_brush_.Get());
        const wchar_t* vol_txt = state_.muted ? L"🔇" : L"🔊";
        d2d_context_->DrawTextW(vol_txt, static_cast<UINT32>(wcslen(vol_txt)),
                                badge_format_.Get(), vol_btn_rect_, text_white_brush_.Get());
        const wchar_t* fs_txt = state_.fullscreen ? L"⤡" : L"⛶";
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

void OverlayWindow::draw_popup_menus(float dip_w, float dip_h) {
    popup_rows_.clear();
    if (active_popup_ == ActivePopupMenu::None || popup_anim_progress_ <= 0.01f) return;

    const bool is_speed = (active_popup_ == ActivePopupMenu::Speed);
    const float mw = is_speed ? kSpeedMenuWidth : kAvMenuWidth;

    const int av_rows = static_cast<int>(state_.audio_tracks.size()) +
                        static_cast<int>(state_.sub_tracks.size()) + 2;
    const float available_height = dip_h - kMenuBottomOffset - 32.0f;
    if (available_height <= 0.0f) return;
    const float desired_height = is_speed
        ? kSpeedMenuHeight
        : std::clamp(76.0f + av_rows * 34.0f, 180.0f, kAvMenuHeight);
    const float mh = std::min(desired_height, available_height);

    const float anchor_right = is_speed ? (speed_chip_rect_.right + 8.0f) : (av_btn_rect_.right + 8.0f);
    const float left = std::clamp(anchor_right - mw, 12.0f, std::max(12.0f, dip_w - mw - 12.0f));
    const float bottom = dip_h - kMenuBottomOffset;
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
    draw_glass_surface(popup_rect_, kMenuRadius, true, t);

    float y = top + 6.0f;
    auto draw_header = [&](const wchar_t* title) {
        if (title_format_ && text_muted_brush_) {
            d2d_context_->DrawTextW(title, static_cast<UINT32>(wcslen(title)),
                                    title_format_.Get(),
                                    {left + 16.0f, y + 6.0f, left + mw - 12.0f, y + 24.0f},
                                    text_muted_brush_.Get());
        }
        y += 28.0f;
    };

    auto draw_row = [&](int group, int idx, int64_t track_id,
                        const std::wstring& label, const std::wstring& right_hint, bool checked) {
        const D2D1_RECT_F row_rc{left + 6.0f, y, left + mw - 6.0f, y + 34.0f};
        const int hit_idx = static_cast<int>(popup_rows_.size());
        popup_rows_.push_back({active_popup_, group, idx, track_id, row_rc});

        if (checked && glass_chip_active_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(row_rc, 12.0f, 12.0f), glass_chip_active_.Get());
        } else if (hit_idx == hovered_popup_row_ && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(row_rc, 12.0f, 12.0f), glass_hover_.Get());
        }

        if (checked && text_white_brush_) {
            const float cx = row_rc.left + 14.0f;
            const float cy = (row_rc.top + row_rc.bottom) * 0.5f;
            d2d_context_->DrawLine({cx - 4.0f, cy}, {cx - 1.0f, cy + 3.5f}, text_white_brush_.Get(), 2.0f);
            d2d_context_->DrawLine({cx - 1.0f, cy + 3.5f}, {cx + 5.0f, cy - 3.5f}, text_white_brush_.Get(), 2.0f);
        }

        if (text_format_ && text_white_brush_) {
            const float text_r = right_hint.empty() ? (row_rc.right - 10.0f) : (row_rc.right - 56.0f);
            d2d_context_->DrawTextW(label.c_str(), static_cast<UINT32>(label.size()),
                                    text_format_.Get(),
                                    {row_rc.left + 28.0f, row_rc.top + 7.0f, text_r, row_rc.bottom - 5.0f},
                                    text_white_brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        if (!right_hint.empty() && title_format_ && text_muted_brush_) {
            d2d_context_->DrawTextW(right_hint.c_str(), static_cast<UINT32>(right_hint.size()),
                                    title_format_.Get(),
                                    {row_rc.right - 54.0f, row_rc.top + 9.0f, row_rc.right - 10.0f, row_rc.bottom - 5.0f},
                                    text_muted_brush_.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        y += 34.0f;
    };

    if (is_speed) {
        draw_header(L"Скорость");
        for (int i = 0; i < static_cast<int>(kSpeedPresets.size()); ++i) {
            const double sp = kSpeedPresets[i];
            const bool active = std::abs(state_.speed - sp) < 0.01;
            draw_row(0, i, 0, format_speed_menu_label(sp), L"", active);
        }
    } else {
        draw_header(L"Аудио");
        for (int i = 0; i < static_cast<int>(state_.audio_tracks.size()); ++i) {
            const auto& tr = state_.audio_tracks[i];
            draw_row(1, i, tr.id, tr.title, tr.channels, tr.selected);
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
        draw_row(2, -1, 0, L"Выкл.", L"", !any_sub_selected);
        for (int i = 0; i < static_cast<int>(state_.sub_tracks.size()); ++i) {
            const auto& tr = state_.sub_tracks[i];
            draw_row(2, i, tr.id, tr.title, L"", tr.selected);
        }
        draw_row(3, 0, 0, L"Добавить файл…", L"", false);
    }

    d2d_context_->SetTransform(old_transform);
}

void OverlayWindow::draw_playlist_drawer(float dip_w, float dip_h) {
    playlist_row_rects_.clear();
    if (playlist_anim_progress_ <= 0.01f) return;

    const float t = std::clamp(playlist_anim_progress_, 0.0f, 1.0f);
    const float pw = std::min(kPlaylistWidth, std::max(200.0f, dip_w - 24.0f));
    const float slide_offset = (1.0f - t) * (pw + 24.0f);
    const float left = dip_w - pw - 12.0f + slide_offset;
    const float top = 40.0f;
    const float bottom = std::max(top + 160.0f, dip_h - kMenuBottomOffset);

    playlist_panel_rect_ = D2D1::RectF(left, top, left + pw, bottom);
    draw_glass_surface(playlist_panel_rect_, kMenuRadius, true, t);

    // Заголовок панели
    if (title_format_ && text_muted_brush_) {
        const std::wstring hdr = std::format(L"Плейлист ({})", state_.playlist_titles.size());
        d2d_context_->DrawTextW(hdr.c_str(), static_cast<UINT32>(hdr.size()),
                                title_format_.Get(),
                                {left + 16.0f, top + 12.0f, left + pw - 16.0f, top + 30.0f},
                                text_muted_brush_.Get());
    }

    const float list_top = top + 38.0f;
    const float footer_h = 44.0f;
    const float list_bottom = bottom - footer_h - 6.0f;
    const float row_h = 34.0f;

    const float content_h = static_cast<float>(state_.playlist_titles.size()) * row_h;
    const float max_scroll = std::max(0.0f, content_h - (list_bottom - list_top));
    playlist_scroll_y_ = std::clamp(playlist_scroll_y_, 0.0f, max_scroll);

    const D2D1_RECT_F clip_rc{left + 6.0f, list_top, left + pw - 6.0f, list_bottom};
    d2d_context_->PushAxisAlignedClip(clip_rc, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    for (size_t i = 0; i < state_.playlist_titles.size(); ++i) {
        const float ry = list_top + static_cast<float>(i) * row_h - playlist_scroll_y_;
        const D2D1_RECT_F row_rc{left + 6.0f, ry, left + pw - 6.0f, ry + row_h};
        playlist_row_rects_.push_back(row_rc);

        if (row_rc.bottom < list_top || row_rc.top > list_bottom) continue;

        const bool is_cur = (static_cast<int>(i) == state_.playlist_current_index);
        if (is_cur && glass_chip_active_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(row_rc, 12.0f, 12.0f), glass_chip_active_.Get());
        } else if (static_cast<int>(i) == hovered_playlist_row_ && glass_hover_) {
            d2d_context_->FillRoundedRectangle(D2D1::RoundedRect(row_rc, 12.0f, 12.0f), glass_hover_.Get());
        }

        if (text_format_ && text_white_brush_) {
            const std::wstring label = std::format(L"{}. {}", i + 1, state_.playlist_titles[i]);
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

    if (hud_visible_ && hud_alpha_ > 0.01f) {
        draw_top_bar(dip_w);
        draw_play_capsule();
        draw_scrubber_capsule();
        draw_controls_capsule();
        draw_timeline_tooltip(dip_w);
        draw_popup_menus(dip_w, dip_h);
        draw_playlist_drawer(dip_w, dip_h);
    }
    draw_osd(dip_w);

    const HRESULT end_hr = d2d_context_->EndDraw();
    const HRESULT pres_hr = swap_chain_->Present(1, 0);
    if (end_hr == D2DERR_RECREATE_TARGET ||
        pres_hr == DXGI_ERROR_DEVICE_REMOVED ||
        pres_hr == DXGI_ERROR_DEVICE_RESET) {
        release_device_resources();
    }
}

double OverlayWindow::fraction_from_x(float dip_x) const {
    const float w = track_rect_.right - track_rect_.left;
    if (w <= 1.0f) return 0.0;
    return std::clamp(static_cast<double>(dip_x - track_rect_.left) / static_cast<double>(w), 0.0, 1.0);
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
        case WM_TIMER: {
            if (wp == kTimerPopupAnim) {
                step_popup_animation();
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
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.0f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.0f / dpi_;
            cursor_dip_ = {x, y};

            if (!tracking_mouse_) {
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
                TrackMouseEvent(&tme);
                tracking_mouse_ = true;
            }
            if (on_user_activity) on_user_activity();

            bool needs_redraw = true;
            const D2D1_RECT_F scrub_hit{
                track_rect_.left - 8.0f, scrub_capsule_rect_.top + 6.0f,
                track_rect_.right + 8.0f, scrub_capsule_rect_.bottom - 6.0f
            };
            const bool was_progress_hovered = progress_hovered_;
            const bool next_hovered = pt_in_rect(scrub_hit, x, y);
            progress_hovered_ = next_hovered;

            if (scrubbing_) {
                scrub_fraction_ = fraction_from_x(x);
                hover_x_dip_ = x;
                if (on_seek_fraction) on_seek_fraction(scrub_fraction_, false);
                if (on_request_thumbnail && state_.duration > 0.0) {
                    on_request_thumbnail(scrub_fraction_ * state_.duration);
                }
            } else if (next_hovered) {
                hover_fraction_ = fraction_from_x(x);
                hover_x_dip_ = x;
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
                hovered_popup_row_ = new_hov;
            }

            if (playlist_open_ && pt_in_rect(playlist_panel_rect_, x, y)) {
                int pl_hov = -1;
                for (int i = 0; i < static_cast<int>(playlist_row_rects_.size()); ++i) {
                    if (pt_in_rect(playlist_row_rects_[i], x, y)) {
                        pl_hov = i;
                        break;
                    }
                }
                hovered_playlist_row_ = pl_hov;
            } else {
                hovered_playlist_row_ = -1;
            }

            if (window_shown_ && needs_redraw) render();
            return 0;
        }
        case WM_MOUSELEAVE: {
            tracking_mouse_ = false;
            cursor_dip_ = {-1000.0f, -1000.0f};
            progress_hovered_ = false;
            hovered_popup_row_ = -1;
            hovered_playlist_row_ = -1;
            if (!scrubbing_) {
                clear_preview_thumbnail();
            }
            if (window_shown_) render();
            return 0;
        }
        case WM_LBUTTONDOWN: {
            const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.0f / dpi_;
            const float y = static_cast<float>(GET_Y_LPARAM(lp)) * 96.0f / dpi_;
            cursor_dip_ = {x, y};
            if (on_user_activity) on_user_activity();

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
                for (size_t i = 0; i < playlist_row_rects_.size(); ++i) {
                    if (pt_in_rect(playlist_row_rects_[i], x, y)) {
                        if (on_select_playlist_item) on_select_playlist_item(i);
                        return 0;
                    }
                }
                return 0;
            }

            // 2. Клик по открытому попап-меню
            if (active_popup_ != ActivePopupMenu::None && pt_in_rect(popup_rect_, x, y)) {
                for (const auto& row : popup_rows_) {
                    if (!pt_in_rect(row.rect, x, y)) continue;
                    if (row.group == 0 && on_select_speed) {
                        on_select_speed(kSpeedPresets[static_cast<size_t>(row.index)]);
                    } else if (row.group == 1 && on_select_audio) {
                        on_select_audio(row.track_id);
                    } else if (row.group == 2 && on_select_sub) {
                        on_select_sub(row.track_id);
                    } else if (row.group == 3 && on_add_sub_file) {
                        set_popup_menu(ActivePopupMenu::None);
                        on_add_sub_file();
                        return 0;
                    }
                    set_popup_menu(ActivePopupMenu::None);
                    return 0;
                }
                return 0;
            }

            // Клик вне меню — закрываем попап
            if (active_popup_ != ActivePopupMenu::None &&
                !pt_in_rect(speed_chip_rect_, x, y) &&
                !pt_in_rect(av_btn_rect_, x, y)) {
                set_popup_menu(ActivePopupMenu::None);
            }

            // 3. Верхняя панель: кнопка плейлиста и оконные кнопки
            if (pt_in_rect(playlist_btn_rect_, x, y)) { toggle_playlist(); return 0; }
            if (pt_in_rect(win_btn_rects_[0], x, y)) { if (on_minimize) on_minimize(); return 0; }
            if (pt_in_rect(win_btn_rects_[1], x, y)) { if (on_maximize_restore) on_maximize_restore(); return 0; }
            if (pt_in_rect(win_btn_rects_[2], x, y)) { if (on_close) on_close(); return 0; }

            // 4. Капсулы внизу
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
                if (on_toggle_fullscreen) on_toggle_fullscreen();
                return 0;
            }

            // 5. Начало скраббинга
            const D2D1_RECT_F scrub_hit{
                track_rect_.left - 8.0f, scrub_capsule_rect_.top + 6.0f,
                track_rect_.right + 8.0f, scrub_capsule_rect_.bottom - 6.0f
            };
            if (pt_in_rect(scrub_hit, x, y)) {
                scrubbing_ = true;
                SetCapture(hwnd_);
                scrub_fraction_ = fraction_from_x(x);
                if (!popup_timer_active_) {
                    SetTimer(hwnd_, kTimerPopupAnim, kPopupAnimMs, nullptr);
                    popup_timer_active_ = true;
                }
                if (on_seek_fraction) on_seek_fraction(scrub_fraction_, false);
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

            if (on_toggle_play) on_toggle_play();
            return 0;
        }
        case WM_LBUTTONUP: {
            if (scrubbing_) {
                const float x = static_cast<float>(GET_X_LPARAM(lp)) * 96.0f / dpi_;
                const double frac = fraction_from_x(x);
                finish_scrubbing(true);
                if (on_seek_fraction) on_seek_fraction(frac, true);
                render();
            }
            return 0;
        }
        case WM_CAPTURECHANGED: {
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
            if (playlist_open_ && pt_in_rect(playlist_panel_rect_, cursor_dip_.x, cursor_dip_.y)) {
                const int delta = GET_WHEEL_DELTA_WPARAM(wp);
                playlist_scroll_y_ = std::max(0.0f, playlist_scroll_y_ - (delta > 0 ? 48.0f : -48.0f));
                if (window_shown_) render();
                return 0;
            }
            if (owner_hwnd_) {
                return SendMessageW(owner_hwnd_, msg, wp, lp);
            }
            break;
        }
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
