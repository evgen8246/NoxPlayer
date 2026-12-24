#include "overlay_window.hpp"
#include "startup_clock.hpp"
#include "resource.h"

#include <algorithm>
#include <wincodec.h>

using Microsoft::WRL::ComPtr;

namespace {
ComPtr<ID3D11Device> create_overlay_device() {
    ComPtr<ID3D11Device> device;
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    auto create_device = [&](D3D_DRIVER_TYPE driver) {
        return D3D11CreateDevice(nullptr, driver, nullptr, flags,
            levels, ARRAYSIZE(levels), D3D11_SDK_VERSION,
            device.ReleaseAndGetAddressOf(), nullptr, nullptr);
    };
    if (FAILED(create_device(D3D_DRIVER_TYPE_HARDWARE)) &&
        FAILED(create_device(D3D_DRIVER_TYPE_WARP))) {
        return {};
    }
    return device;
}

bool decode_home_logo(UINT& out_w, UINT& out_h, std::vector<BYTE>& out_bgra) {
    out_w = 0;
    out_h = 0;
    out_bgra.clear();
    const auto module = GetModuleHandleW(nullptr);
    const auto resource = FindResourceW(module, MAKEINTRESOURCEW(IDR_APP_LOGO), RT_RCDATA);
    if (!resource) return false;
    const auto loaded = LoadResource(module, resource);
    if (!loaded) return false;
    auto* bytes = static_cast<BYTE*>(LockResource(loaded));
    const DWORD size = SizeofResource(module, resource);
    if (!bytes || !size) return false;

    const HRESULT com_hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> converter;
    bool ok = false;
    if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
            IID_PPV_ARGS(&factory))) &&
        SUCCEEDED(factory->CreateStream(&stream)) &&
        SUCCEEDED(stream->InitializeFromMemory(bytes, size)) &&
        SUCCEEDED(factory->CreateDecoderFromStream(stream.Get(), nullptr,
            WICDecodeMetadataCacheOnLoad, &decoder)) &&
        SUCCEEDED(decoder->GetFrame(0, &frame)) &&
        SUCCEEDED(factory->CreateFormatConverter(&converter)) &&
        SUCCEEDED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
        UINT w = 0, h = 0;
        if (SUCCEEDED(converter->GetSize(&w, &h)) && w > 0 && h > 0 && w <= 2048 && h <= 2048) {
            const UINT stride = w * 4;
            std::vector<BYTE> pixels(static_cast<size_t>(stride) * h);
            if (SUCCEEDED(converter->CopyPixels(nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data()))) {
                out_w = w;
                out_h = h;
                out_bgra = std::move(pixels);
                ok = true;
            }
        }
    }
    if (SUCCEEDED(com_hr)) CoUninitialize();
    return ok;
}
}

void OverlayWindow::begin_graphics(UINT ready_message, const FirstPaint&) {
    // Start D3D11 device creation and PNG logo decode immediately so they
    // overlap with ShowWindow, UpdateWindow, D2D1CreateFactory and DWrite init.
    device_worker_ = std::thread([this, owner = owner_hwnd_, ready_message] {
        prepared_device_ = create_overlay_device();
        decode_home_logo(prepared_logo_.width, prepared_logo_.height, prepared_logo_.bgra);
        PostMessageW(owner, ready_message, 0, 0);
    });
    ensure_factories();
}

void OverlayWindow::release_glass_brushes() {
    glass_chip_active_.Reset();
    glass_hover_.Reset();
    glass_divider_.Reset();
    track_bg_brush_.Reset();
    track_fg_brush_.Reset();
    thumb_fill_brush_.Reset();
    text_white_brush_.Reset();
    text_muted_brush_.Reset();
    theme_brush_.Reset();
    title_sheen_.Reset();
    glass_sheen_.Reset();
}

// Everything whose size or DPI follows the window.
void OverlayWindow::release_window_bitmaps() {
    if (d2d_context_) d2d_context_->SetTarget(nullptr);
    target_bitmap_.Reset();
    scene_.Reset();
    under_.Reset();
    panel_.Reset();
    panel_copy_.Reset();
}

void OverlayWindow::release_device_resources() {
    invalidate_visual_cache();
    release_glass_brushes();
    stop_backdrop();
    capture_failed_ = false;
    release_window_bitmaps();
    shadow_.Reset();
    tone_.Reset();
    blur_.Reset();
    home_logo_.Reset();
    dcomp_visual_.Reset();
    dcomp_target_.Reset();
    dcomp_device_.Reset();
    swap_chain_.Reset();
    d2d_context_.Reset();
    d2d_device_.Reset();
    dxgi_device_.Reset();
    d3d_device_.Reset();
}

void OverlayWindow::load_home_logo() {
    if (!d2d_context_) return;
    if (!prepared_logo_.bgra.empty() && prepared_logo_.width > 0 && prepared_logo_.height > 0) {
        const auto props = D2D1::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_NONE,
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
            dpi_, dpi_
        );
        d2d_context_->CreateBitmap(
            D2D1::SizeU(prepared_logo_.width, prepared_logo_.height),
            prepared_logo_.bgra.data(), prepared_logo_.width * 4, &props, home_logo_.GetAddressOf());
        return;
    }
    UINT w = 0, h = 0;
    std::vector<BYTE> pixels;
    if (!decode_home_logo(w, h, pixels)) return;
    const auto props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_NONE,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi_, dpi_
    );
    d2d_context_->CreateBitmap(
        D2D1::SizeU(w, h), pixels.data(), w * 4, &props, home_logo_.GetAddressOf());
}

bool OverlayWindow::ensure_device_resources() {
    if (!window_shown_) return false;
    if (d2d_context_ && swap_chain_ && target_bitmap_) return true;
    if (!hwnd_ || !d2d_factory_) return false;
    if (create_device_resources()) return true;
    release_device_resources();
    return false;
}

bool OverlayWindow::create_device_resources() {
    if (!d3d_device_) d3d_device_ = create_overlay_device();
    if (!d3d_device_) return false;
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
    if (FAILED(dcomp_visual_->SetContent(swap_chain_.Get())) ||
        FAILED(dcomp_target_->SetRoot(dcomp_visual_.Get())) ||
        FAILED(dcomp_device_->Commit())) return false;

    return attach_back_buffer();
}

bool OverlayWindow::attach_back_buffer() {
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
    width = std::max<UINT>(1, width);
    height = std::max<UINT>(1, height);
    if (width == pixel_w_ && height == pixel_h_) return;

    pixel_w_ = width;
    pixel_h_ = height;
    if (!swap_chain_ || !d2d_context_) return;

    release_window_bitmaps();
    if (FAILED(swap_chain_->ResizeBuffers(0, pixel_w_, pixel_h_, DXGI_FORMAT_UNKNOWN, 0)) ||
        !attach_back_buffer()) {
        release_device_resources();
    }
}

void OverlayWindow::ensure_glass_brushes() {
    if (!d2d_context_ || theme_brush_) return;

    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.22f), &glass_chip_active_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.14f), &glass_hover_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.16f), &glass_divider_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.30f), &track_bg_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 1.0f),  &track_fg_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(0.96f, 0.96f, 0.98f, 0.96f), &thumb_fill_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.92f), &text_white_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.72f), &text_muted_brush_);
    d2d_context_->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::White), &theme_brush_);
    // Each element sets the position and the strength of its highlight.
    const auto fade = [&](UINT32 color) {
        const D2D1_GRADIENT_STOP stops[] = {{0.f, D2D1::ColorF(color, 1.f)}, {1.f, D2D1::ColorF(color, 0.f)}};
        ComPtr<ID2D1GradientStopCollection> result;
        d2d_context_->CreateGradientStopCollection(stops, ARRAYSIZE(stops), &result);
        return result;
    };
    if (const auto stops = fade(0xe1ebff)) {
        d2d_context_->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties({}, {0.f, 1.f}), stops.Get(), &title_sheen_);
    }
    if (const auto stops = fade(0xffffff)) {
        d2d_context_->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties({}, {}, 1.f, 1.f), stops.Get(), &glass_sheen_);
    }
}
