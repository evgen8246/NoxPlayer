#include "overlay_window.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>

using Microsoft::WRL::ComPtr;

void OverlayWindow::draw_home(float w, float h) {
    using namespace D2D1;
    auto* dc = d2d_context_.Get();
    dc->Clear(ColorF(0x111119, .17f));
    ensure_glass_brushes();
    const float scale = std::min(w / 1280.f, h / 720.f);
    if (scale <= 0 || !dwrite_factory_) return;
    const float left = (w - 1280 * scale) / 2;
    const float top = (h - 720 * scale) / 2;
    auto box = [&](float x, float y, float width, float height) {
        return RectF(left + x * scale, top + y * scale,
                     left + (x + width) * scale, top + (y + height) * scale);
    };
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
    label(L"Продолжить просмотр", box(64,88,720,44), 32);
    home_url_ = box(880,88,168,44);
    home_file_ = box(1060,88,156,44);
    glass(home_url_, 22, design_theme::home_link);
    draw_shadow(RoundedRect(home_file_, 22*scale, 22*scale), design_theme::home_link.shadow * scale,
                4*scale, ColorF(0x000000, .467f));
    dc->FillRoundedRectangle(RoundedRect(home_file_,22*scale,22*scale),white(hover(home_file_) ? .86f : 1.f));
    label(L"Открыть ссылку",home_url_,14,true);
    label(L"Открыть файл",home_file_,14,true,true);

    constexpr UINT32 first[] = {0xf3a46a,0x4fb3bf,0x8fbf6a,0xe07a9b};
    constexpr UINT32 last[] = {0x3b2a5e,0x0f2a4a,0x173826,0x2b1746};
    if (recent.items().empty())
        label(L"Здесь появятся видео, которые вы начали смотреть", box(64,184,1152,168),18,true);
    for (size_t i = 0; i < recent.items().size(); ++i) {
        const auto& item = recent.items()[i];
        const float x = 64 + 294 * static_cast<float>(i);
        cards_[i] = box(x,184,270,218);
        const auto r = box(x,184,270,168);
        const auto shape = RoundedRect(r,18*scale,18*scale);
        // linear-gradient(63deg): from the lower left to the upper right corner.
        const float length = 270*.89101f + 168*.45399f;
        const auto reach = Point2F(.89101f*length/2*scale, -.45399f*length/2*scale);
        const auto mid = Point2F((r.left+r.right)/2, (r.top+r.bottom)/2);
        auto colors = stops(ColorF(first[i]),ColorF(last[i]));
        ComPtr<ID2D1LinearGradientBrush> fill;
        if (colors && SUCCEEDED(dc->CreateLinearGradientBrush(
                LinearGradientBrushProperties({mid.x-reach.x,mid.y-reach.y},{mid.x+reach.x,mid.y+reach.y}),
                colors.Get(),fill.GetAddressOf())))
            dc->FillRoundedRectangle(shape,fill.Get());
        dc->DrawRoundedRectangle(shape,white(hover(cards_[i]) ? .9f : .16f));
        auto bar = box(x+12,338,246,4);
        dc->FillRoundedRectangle(RoundedRect(bar,2,2),white(.3f));
        bar.right = bar.left + (bar.right-bar.left)*static_cast<float>(item.position/item.duration);
        dc->FillRoundedRectangle(RoundedRect(bar,2,2),white());
        label(std::filesystem::path(item.path).stem().wstring(),box(x,362,270,19),14);
        label(std::format(L"Осталось {:.0f} мин",std::ceil((item.duration-item.position)/60)),
              box(x,384,270,17),12);
    }
    home_drop_ = box(64,472,1152,200);
    glass(home_drop_, 32, design_theme::home_drop);
    constexpr D2D1_POINT_2F folder[] = {
        {627,550}, {627,532}, {630,529}, {637,529}, {640,532},
        {651,532}, {654,535}, {654,550}, {651,553}, {630,553}, {627,550}
    };
    auto point = [&](D2D1_POINT_2F p) { return Point2F(left+p.x*scale,top+p.y*scale); };
    for (size_t i = 1; i < std::size(folder); ++i)
        dc->DrawLine(point(folder[i-1]),point(folder[i]),white(),2*scale);
    label(L"Перетащите видео или папку",box(64,567,1152,24),18,true);
    label(L"MP4, MKV, MOV, AVI",box(64,601,1152,18),13,true);
}
