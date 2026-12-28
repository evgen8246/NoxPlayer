#include "overlay_window.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>

using Microsoft::WRL::ComPtr;

void OverlayWindow::enable_home_frames() {
    home_frames_enabled_ = true;
    if (is_home()) {
        request_home_frames();
        render();
    }
}

void OverlayWindow::request_home_frames() {
    if (!home_frames_enabled_) return;
    home_frames_.clear();
    home_loader_.request(recent_.items(), [window = hwnd_] {
        PostMessageW(window, kMsgHomeFrames, 0, 0);
    });
}

void OverlayWindow::draw_home(float w, float h) {
    using namespace D2D1;
    auto* dc = d2d_context_.Get();
    dc->Clear(ColorF(0x111119, .17f));
    ensure_glass_brushes();
    const auto& layout = home_layout_;
    const float scale = layout.scale;
    if (scale <= 0 || !dwrite_factory_) return;
    auto hover = [&](D2D1_RECT_F r) { return pt_in_rect(r, cursor_dip_.x, cursor_dip_.y); };
    auto stops = [&](ColorF a, ColorF b) {
        D2D1_GRADIENT_STOP colors[] = {{0, a}, {1, b}};
        ComPtr<ID2D1GradientStopCollection> result;
        dc->CreateGradientStopCollection(colors, 2, result.GetAddressOf());
        return result;
    };
    auto glow = [&](float x, float y, UINT32 color, float alpha) {
        auto colors = stops(ColorF(color, alpha), ColorF(color, 0.f));
        ComPtr<ID2D1RadialGradientBrush> brush;
        if (colors && SUCCEEDED(dc->CreateRadialGradientBrush(
                RadialGradientBrushProperties(Point2F(x,y), Point2F(), 700*scale, 500*scale),
                colors.Get(), brush.GetAddressOf())))
            dc->FillRectangle(RectF(0,0,w,h), brush.Get());
    };
    glow(.9f*w, 0, 0x4664d2, .4f);
    glow(.18f*w, h, 0xb9507a, .45f);
    // Blur and shadow shrink together with the start page.
    auto glass = [&](const D2D1_RECT_F& r, float radius, design_theme::Glass style) {
        style.blur *= scale;
        style.shadow *= scale;
        draw_themed_glass(r, radius * scale, style);
    };
    ComPtr<ID2D1SolidColorBrush> ink;
    if (FAILED(dc->CreateSolidColorBrush(ColorF(ColorF::White), ink.GetAddressOf()))) return;
    auto white = [&](float alpha = 1.f) {
        ink->SetColor(ColorF(ColorF::White, alpha));
        return ink.Get();
    };
    if (std::abs(home_font_scale_ - scale) > 0.005f) {
        home_fonts_.clear();
        home_font_scale_ = scale;
    }
    auto get_font = [&](float size, bool center) -> IDWriteTextFormat* {
        for (const auto& entry : home_fonts_) {
            if (std::abs(entry.size - size) < 0.01f && entry.center == center) {
                return entry.format.Get();
            }
        }
        ComPtr<IDWriteTextFormat> font;
        if (FAILED(dwrite_factory_->CreateTextFormat(L"Segoe UI", nullptr,
                size >= 18 || center ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_MEDIUM,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size * scale,
                L"ru-RU", font.GetAddressOf()))) return nullptr;
        font->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        font->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        if (center) font->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        auto* raw = font.Get();
        home_fonts_.push_back({size, center, std::move(font)});
        return raw;
    };
    auto label = [&](std::wstring_view value, D2D1_RECT_F rect, float size,
                     bool center = false, bool dark = false) {
        auto* font = get_font(size, center);
        if (!font) return;
        ink->SetColor(dark ? ColorF(0x111111) : ColorF(ColorF::White, size <= 13 ? .72f : 1.f));
        dc->DrawTextW(value.data(), static_cast<UINT32>(value.size()), font, rect,
                      ink.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    };
    label(L"Продолжить просмотр", layout.heading, 32);
    glass(layout.url, 22, design_theme::home_link);
    draw_shadow(RoundedRect(layout.file, 22*scale, 22*scale), design_theme::home_link.shadow * scale,
                4*scale, ColorF(0x000000, .467f));
    dc->FillRoundedRectangle(RoundedRect(layout.file,22*scale,22*scale),white());
    draw_button_hover(layout.url, 22 * scale);
    draw_button_hover(layout.file, 22 * scale, true);
    label(L"Открыть ссылку",layout.url,14,true);
    label(L"Открыть файл",layout.file,14,true,true);

    constexpr UINT32 first[] = {0xf3a46a,0x4fb3bf,0x8fbf6a,0xe07a9b};
    constexpr UINT32 last[] = {0x3b2a5e,0x0f2a4a,0x173826,0x2b1746};
    if (recent_.items().empty())
        label(L"Здесь появятся видео, которые вы начали смотреть", layout.empty_row,18,true);
    for (size_t i = 0; i < recent_.items().size() && i < std::size(layout.cards); ++i) {
        const auto& item = recent_.items()[i];
        const auto& card = layout.cards[i];
        const auto& r = card.frame;
        const auto shape = RoundedRect(r,18*scale,18*scale);
        // linear-gradient(63deg): from the lower left to the upper right corner.
        const float length = (r.right-r.left)*.89101f + (r.bottom-r.top)*.45399f;
        const auto reach = Point2F(.89101f*length/2, -.45399f*length/2);
        const auto mid = Point2F((r.left+r.right)/2, (r.top+r.bottom)/2);
        auto colors = stops(ColorF(first[i]),ColorF(last[i]));
        ComPtr<ID2D1LinearGradientBrush> fill;
        if (colors && SUCCEEDED(dc->CreateLinearGradientBrush(
                LinearGradientBrushProperties({mid.x-reach.x,mid.y-reach.y},{mid.x+reach.x,mid.y+reach.y}),
                colors.Get(),fill.GetAddressOf())))
            dc->FillRoundedRectangle(shape,fill.Get());
        auto frame = std::ranges::find(home_frames_, item.path, &HomeFrame::path);
        if (frame != home_frames_.end() && frame->pixels) {
            const auto& pixels = *frame->pixels;
            if (!frame->bitmap) {
                const auto props = BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                    PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE));
                dc->CreateBitmap(SizeU(pixels.width, pixels.height), pixels.bgra.data(),
                                 pixels.width * 4, &props, &frame->bitmap);
            }
            ComPtr<ID2D1RoundedRectangleGeometry> clip;
            if (frame->bitmap && SUCCEEDED(d2d_factory_->CreateRoundedRectangleGeometry(shape, &clip))) {
                const float zoom = std::max((r.right - r.left) / pixels.width, (r.bottom - r.top) / pixels.height);
                const float half_w = pixels.width * zoom / 2;
                const float half_h = pixels.height * zoom / 2;
                dc->PushLayer(LayerParameters1(r, clip.Get()), nullptr);
                dc->DrawBitmap(frame->bitmap.Get(),
                    RectF(mid.x - half_w, mid.y - half_h, mid.x + half_w, mid.y + half_h),
                    1.f, D2D1_INTERPOLATION_MODE_LINEAR);
                dc->PopLayer();
            }
        }
        dc->DrawRoundedRectangle(shape,white(hover(card.bounds) ? .9f : .16f));
        auto bar = card.progress;
        dc->FillRoundedRectangle(RoundedRect(bar,2,2),white(.3f));
        bar.right = bar.left + (bar.right-bar.left)*static_cast<float>(item.position/item.duration);
        dc->FillRoundedRectangle(RoundedRect(bar,2,2),white());
        label(std::filesystem::path(item.path).stem().wstring(),card.title,14);
        label(std::format(L"Осталось {:.0f} мин",std::ceil((item.duration-item.position)/60)),
              card.remaining,12);
    }
    glass(layout.drop, 32, design_theme::home_drop);
    constexpr D2D1_POINT_2F folder[] = {
        {627,550}, {627,532}, {630,529}, {637,529}, {640,532},
        {651,532}, {654,535}, {654,550}, {651,553}, {630,553}, {627,550}
    };
    const float center = (layout.drop.top + layout.drop.bottom) * .5f;
    auto point = [&](D2D1_POINT_2F p) {
        return Point2F(w * .5f + (p.x - 640) * scale, center + (p.y - 572) * scale);
    };
    for (size_t i = 1; i < std::size(folder); ++i)
        dc->DrawLine(point(folder[i-1]),point(folder[i]),white(),2*scale);
    label(L"Перетащите видео или папку",layout.prompt,18,true);
    label(L"MP4, MKV, MOV, AVI",layout.formats,13,true);
}
