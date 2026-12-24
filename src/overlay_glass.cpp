#include "overlay_window.hpp"

#include <d2d1effects.h>

#include <algorithm>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace {

// How long the HUD may wait for the first captured frame before it is drawn flat.
constexpr ULONGLONG kFirstFrameWaitMs = 120;

bool empty(const D2D1_RECT_F& r) {
    return r.right <= r.left + 1.f || r.bottom <= r.top + 1.f;
}

// CSS saturate() followed by brightness(), for row vectors.
D2D1_MATRIX_5X4_F tone_matrix(float saturation, float brightness) {
    constexpr float luma[] = {.213f, .715f, .072f};
    D2D1_MATRIX_5X4_F matrix{};
    for (int in = 0; in < 3; ++in) {
        for (int out = 0; out < 3; ++out) {
            const float keep = in == out ? saturation : 0.f;
            matrix.m[in][out] = (luma[in] * (1.f - saturation) + keep) * brightness;
        }
    }
    matrix.m[3][3] = 1.f;
    return matrix;
}

} // namespace

bool OverlayWindow::ensure_glass_resources() {
    if (!scene_) {
        const auto target = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi_, dpi_);
        const auto size = D2D1::SizeU(pixel_w_, pixel_h_);
        if (FAILED(d2d_context_->CreateBitmap(size, nullptr, 0, &target, scene_.ReleaseAndGetAddressOf())) ||
            FAILED(d2d_context_->CreateBitmap(size, nullptr, 0, &target, under_.ReleaseAndGetAddressOf()))) {
            scene_.Reset();
            return false;
        }
    }
    if (!shadow_) {
        if (FAILED(d2d_context_->CreateEffect(CLSID_D2D1GaussianBlur, blur_.ReleaseAndGetAddressOf())) ||
            FAILED(d2d_context_->CreateEffect(CLSID_D2D1ColorMatrix, tone_.ReleaseAndGetAddressOf())) ||
            FAILED(d2d_context_->CreateEffect(CLSID_D2D1Shadow, shadow_.ReleaseAndGetAddressOf()))) {
            shadow_.Reset();
            return false;
        }
        blur_->SetValue(D2D1_GAUSSIANBLUR_PROP_BORDER_MODE, D2D1_BORDER_MODE_HARD);
        tone_->SetInputEffect(0, blur_.Get());
        tone_->SetValue(D2D1_COLORMATRIX_PROP_CLAMP_OUTPUT, TRUE);
    }
    return true;
}

// Returns false while the first captured frame is still on its way.
bool OverlayWindow::update_backdrop() {
    const bool wanted = !home_ && state_.has_media &&
        (hud_visible_ || playlist_open_ || osd_visible_ || dialog_);
    if (!wanted) {
        stop_backdrop();
        return true;
    }
    if (!capture_.active() && !capture_failed_) {
        capture_failed_ = !capture_.start(owner_hwnd_, hwnd_, d3d_device_.Get());
        capture_started_ = GetTickCount64();
    }
    if (!capture_.active()) return true;

    if (capture_.update()) {
        const auto props = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), dpi_, dpi_);
        d2d_context_->CreateBitmapFromDxgiSurface(capture_.surface(), &props,
                                                  video_frame_.ReleaseAndGetAddressOf());
    }
    if (video_frame_) return true;

    const ULONGLONG waited = GetTickCount64() - capture_started_;
    if (waited >= kFirstFrameWaitMs) return true;
    SetTimer(hwnd_, kTimerBackdrop, static_cast<UINT>(kFirstFrameWaitMs - waited), nullptr);
    return false;
}

void OverlayWindow::stop_backdrop() {
    if (!capture_.active()) return;
    KillTimer(hwnd_, kTimerBackdrop);
    video_frame_.Reset();
    capture_.stop();
}

// Collects what is visible under an area: the video, then the overlay drawn so
// far. Leaves the result in under_ and restores the render target.
void OverlayWindow::collect_backdrop(const D2D1_RECT_F& area) {
    ComPtr<ID2D1Image> target;
    D2D1::Matrix3x2F transform;
    d2d_context_->GetTarget(&target);
    d2d_context_->GetTransform(&transform);

    d2d_context_->SetTarget(under_.Get());
    d2d_context_->SetTransform(D2D1::IdentityMatrix());
    d2d_context_->PushAxisAlignedClip(area, D2D1_ANTIALIAS_MODE_ALIASED);
    // The start page is translucent, and its colours must reach the filter that
    // way. Over a video everything is opaque.
    d2d_context_->Clear(D2D1::ColorF(0x000000, home_ ? 0.f : 1.f));
    if (video_frame_ && !home_) {
        const POINT offset = capture_.client_offset();
        const auto size = video_frame_->GetSize();
        const float x = -static_cast<float>(offset.x) * 96.f / dpi_;
        const float y = -static_cast<float>(offset.y) * 96.f / dpi_;
        d2d_context_->DrawBitmap(video_frame_.Get(), D2D1::RectF(x, y, x + size.width, y + size.height),
                                 1.f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    }
    d2d_context_->DrawBitmap(scene_.Get(), nullptr, 1.f, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    d2d_context_->PopAxisAlignedClip();

    d2d_context_->SetTarget(target.Get());
    d2d_context_->SetTransform(transform);
}

// Fills a shape with the blurred contents of under_. The offset maps the
// current target to window coordinates.
void OverlayWindow::fill_backdrop(const D2D1_ROUNDED_RECT& shape, const design_theme::Glass& glass,
                                  float alpha, D2D1_POINT_2F offset) {
    blur_->SetInput(0, under_.Get());
    blur_->SetValue(D2D1_GAUSSIANBLUR_PROP_STANDARD_DEVIATION, glass.blur);
    tone_->SetValue(D2D1_COLORMATRIX_PROP_COLOR_MATRIX, tone_matrix(glass.saturation, glass.brightness));
    ComPtr<ID2D1Image> image;
    tone_->GetOutput(&image);

    D2D1::Matrix3x2F to_target;
    d2d_context_->GetTransform(&to_target);
    if (!to_target.Invert()) return;
    const auto window = scene_->GetSize();
    ComPtr<ID2D1ImageBrush> brush;
    if (FAILED(d2d_context_->CreateImageBrush(image.Get(),
            D2D1::ImageBrushProperties(D2D1::RectF(0.f, 0.f, window.width, window.height)),
            D2D1::BrushProperties(alpha, D2D1::Matrix3x2F::Translation(-offset.x, -offset.y) * to_target),
            &brush))) return;
    if (glass.covers && home_) {
        theme_brush_->SetColor(D2D1::ColorF(0x000000, alpha));
        d2d_context_->FillRoundedRectangle(shape, theme_brush_.Get());
    }
    d2d_context_->FillRoundedRectangle(shape, brush.Get());
}

// A CSS box shadow: it surrounds the shape but never darkens its inside.
void OverlayWindow::draw_shadow(const D2D1_ROUNDED_RECT& shape, float size, float drop,
                                const D2D1_COLOR_F& color) {
    if (size <= 0.f || color.a <= .001f || !shadow_) return;
    ComPtr<ID2D1Image> target;
    ComPtr<ID2D1CommandList> silhouette;
    D2D1::Matrix3x2F transform;
    d2d_context_->GetTarget(&target);
    d2d_context_->GetTransform(&transform);
    if (FAILED(d2d_context_->CreateCommandList(&silhouette))) return;
    d2d_context_->SetTarget(silhouette.Get());
    d2d_context_->SetTransform(D2D1::IdentityMatrix());
    theme_brush_->SetColor(D2D1::ColorF(D2D1::ColorF::Black));
    d2d_context_->FillRoundedRectangle(shape, theme_brush_.Get());
    d2d_context_->SetTarget(target.Get());
    d2d_context_->SetTransform(transform);
    if (FAILED(silhouette->Close())) return;

    const float reach = size * 1.5f + drop;
    const D2D1_RECT_F around{shape.rect.left - reach, shape.rect.top - reach,
                             shape.rect.right + reach, shape.rect.bottom + reach};
    ComPtr<ID2D1RectangleGeometry> outer;
    ComPtr<ID2D1RoundedRectangleGeometry> inner;
    ComPtr<ID2D1GeometryGroup> outside;
    if (FAILED(d2d_factory_->CreateRectangleGeometry(around, &outer)) ||
        FAILED(d2d_factory_->CreateRoundedRectangleGeometry(shape, &inner))) return;
    ID2D1Geometry* parts[] = {outer.Get(), inner.Get()};
    if (FAILED(d2d_factory_->CreateGeometryGroup(D2D1_FILL_MODE_ALTERNATE, parts, 2, &outside))) return;

    shadow_->SetInput(0, silhouette.Get());
    shadow_->SetValue(D2D1_SHADOW_PROP_BLUR_STANDARD_DEVIATION, size * .5f);
    shadow_->SetValue(D2D1_SHADOW_PROP_COLOR, D2D1::Vector4F(color.r, color.g, color.b, color.a));
    d2d_context_->PushLayer(D2D1::LayerParameters1(around, outside.Get()), nullptr);
    d2d_context_->DrawImage(shadow_.Get(), D2D1::Point2F(0.f, drop));
    d2d_context_->PopLayer();
}

void OverlayWindow::draw_glass_shadow(const D2D1_RECT_F& rect, float radius,
                                      const design_theme::Glass& glass, float alpha) {
    const bool title = glass.sheen == design_theme::Sheen::Title;
    draw_shadow(D2D1::RoundedRect(rect, radius, radius), glass.shadow, std::min(title ? 8.f : 4.f, glass.shadow),
                title ? D2D1::ColorF(0x080d1c, .396f * alpha) : D2D1::ColorF(0x000000, .467f * alpha));
}

// The tint, highlight and rim. Gradients repeat the CSS of the design editor.
void OverlayWindow::draw_glass_tint(const D2D1_RECT_F& rect, float radius,
                                    const design_theme::Glass& glass, float alpha) {
    const auto shape = D2D1::RoundedRect(rect, radius, radius);
    theme_brush_->SetColor(D2D1::ColorF(glass.fill, glass.opacity * alpha));
    d2d_context_->FillRoundedRectangle(shape, theme_brush_.Get());

    const float w = rect.right - rect.left;
    const float h = rect.bottom - rect.top;
    if (glass.shine > 0.f && glass.sheen == design_theme::Sheen::Title && title_sheen_) {
        // linear-gradient(108deg, ..., transparent 82%)
        constexpr float dx = .95106f, dy = .30902f;
        const float length = w * dx + h * dy;
        const D2D1_POINT_2F start{rect.left + (w - dx * length) * .5f, rect.top + (h - dy * length) * .5f};
        title_sheen_->SetStartPoint(start);
        title_sheen_->SetEndPoint({start.x + dx * length * .82f, start.y + dy * length * .82f});
        title_sheen_->SetOpacity(glass.shine * alpha);
        d2d_context_->FillRoundedRectangle(shape, title_sheen_.Get());
    } else if (glass.shine > 0.f && glass_sheen_) {
        // radial-gradient(ellipse at 25% -55%, ..., transparent 68%)
        constexpr float reach = .68f * 1.41421f;
        glass_sheen_->SetCenter({rect.left + .25f * w, rect.top - .55f * h});
        glass_sheen_->SetRadiusX(.75f * w * reach);
        glass_sheen_->SetRadiusY(1.55f * h * reach);
        glass_sheen_->SetOpacity(glass.shine * alpha);
        d2d_context_->FillRoundedRectangle(shape, glass_sheen_.Get());
    }

    const D2D1_RECT_F inside{rect.left + .5f, rect.top + .5f, rect.right - .5f, rect.bottom - .5f};
    theme_brush_->SetColor(D2D1::ColorF(glass.rim, glass.rim_opacity * alpha));
    d2d_context_->DrawRoundedRectangle(D2D1::RoundedRect(inside, radius - .5f, radius - .5f),
                                       theme_brush_.Get(), 1.f);
}

void OverlayWindow::draw_themed_glass(const D2D1_RECT_F& rect, float radius,
                                      const design_theme::Glass& glass, float alpha) {
    if (!theme_brush_ || empty(rect) || alpha <= .001f) return;
    radius = std::min(radius, std::min(rect.right - rect.left, rect.bottom - rect.top) * .5f);

    // Without a captured frame the picture under the glass is unknown, so only
    // the tint is drawn and the video shows through unchanged.
    const bool blurred = home_ || video_frame_;
    if (blurred) {
        D2D1::Matrix3x2F transform;
        d2d_context_->GetTransform(&transform);
        const auto a = transform.TransformPoint({rect.left, rect.top});
        const auto b = transform.TransformPoint({rect.right, rect.bottom});
        const float margin = glass.blur * 3.f + 2.f;
        collect_backdrop({a.x - margin, a.y - margin, b.x + margin, b.y + margin});
    }
    draw_glass_shadow(rect, radius, glass, alpha);
    if (blurred) fill_backdrop(D2D1::RoundedRect(rect, radius, radius), glass, alpha, {});
    draw_glass_tint(rect, radius, glass, alpha);
}

design_theme::Glass OverlayWindow::hud_glass() const {
    auto g = design_theme::hud;
    if (pip_) g.opacity = 1.0f - (1.0f - g.opacity) * 0.5f;
    return g;
}

D2D1_RECT_F OverlayWindow::dialog_rect() const {
    RECT r{};
    if (!dialog_ || !GetWindowRect(dialog_, &r)) return {};
    MapWindowPoints(HWND_DESKTOP, hwnd_, reinterpret_cast<POINT*>(&r), 2);
    const float scale = 96.f / dpi_;
    return {r.left * scale, r.top * scale, r.right * scale, r.bottom * scale};
}

void OverlayWindow::set_dialog(HWND dialog, const design_theme::Glass& glass) {
    dialog_ = dialog;
    dialog_glass_ = glass;
    if (window_shown_) render();
}

// Win32 controls cannot be drawn over a translucent window, so the dialog gets
// its glass as an opaque picture of everything below it.
bool OverlayWindow::copy_dialog_backdrop(SIZE size, std::uint32_t* pixels) {
    const auto rect = dialog_rect();
    if (empty(rect) || size.cx <= 0 || size.cy <= 0 || !d2d_context_ || !scene_ || !shadow_ || !theme_brush_)
        return false;

    const auto wanted = D2D1::SizeU(static_cast<UINT32>(size.cx), static_cast<UINT32>(size.cy));
    if (!panel_ || panel_->GetPixelSize().width != wanted.width || panel_->GetPixelSize().height != wanted.height) {
        const auto format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
        const auto drawn = D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET, format, dpi_, dpi_);
        const auto read = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_CPU_READ | D2D1_BITMAP_OPTIONS_CANNOT_DRAW, format, dpi_, dpi_);
        if (FAILED(d2d_context_->CreateBitmap(wanted, nullptr, 0, &drawn, panel_.ReleaseAndGetAddressOf())) ||
            FAILED(d2d_context_->CreateBitmap(wanted, nullptr, 0, &read, panel_copy_.ReleaseAndGetAddressOf()))) {
            panel_.Reset();
            return false;
        }
    }

    const D2D1_RECT_F local{0.f, 0.f, rect.right - rect.left, rect.bottom - rect.top};
    const float margin = dialog_glass_.blur * 3.f + 2.f;
    d2d_context_->BeginDraw();
    d2d_context_->SetTarget(panel_.Get());
    d2d_context_->SetTransform(D2D1::IdentityMatrix());
    collect_backdrop({rect.left - margin, rect.top - margin, rect.right + margin, rect.bottom + margin});
    d2d_context_->Clear(D2D1::ColorF(D2D1::ColorF::Black));
    // The unblurred picture stays visible outside the rounded corners.
    d2d_context_->DrawImage(under_.Get(), D2D1::Point2F(-rect.left, -rect.top),
                            D2D1_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
    fill_backdrop(D2D1::RoundedRect(local, design_theme::dialog_radius, design_theme::dialog_radius),
                  dialog_glass_, 1.f, {rect.left, rect.top});
    draw_glass_tint(local, design_theme::dialog_radius, dialog_glass_, 1.f);
    const HRESULT drawn = d2d_context_->EndDraw();
    d2d_context_->SetTarget(nullptr);

    D2D1_MAPPED_RECT mapped{};
    if (FAILED(drawn) || FAILED(panel_copy_->CopyFromBitmap(nullptr, panel_.Get(), nullptr)) ||
        FAILED(panel_copy_->Map(D2D1_MAP_OPTIONS_READ, &mapped))) return false;
    for (LONG y = 0; y < size.cy; ++y) {
        memcpy(pixels + static_cast<size_t>(y) * size.cx, mapped.bits + static_cast<size_t>(y) * mapped.pitch,
               static_cast<size_t>(size.cx) * 4);
    }
    panel_copy_->Unmap();
    return true;
}
