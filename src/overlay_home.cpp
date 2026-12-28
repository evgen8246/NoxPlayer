#include "overlay_window.hpp"
#include "thumb_decoder.hpp"
#include "thumbnail_request.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>

using Microsoft::WRL::ComPtr;

void OverlayWindow::enable_home_frames() {
    home_frames_enabled_ = true;
    if (is_home()) render();
}

void OverlayWindow::refresh_home_frames() {
    if (!home_frames_enabled_) return;
    const auto& items = recent_.items();
    const auto contains = [](const auto& list, const auto& path) {
        return std::ranges::any_of(list, [&](const auto& item) { return item.path == path; });
    };
    {
        std::lock_guard lock(home_frames_mutex_);
        for (auto& frame : decoded_home_frames_)
            if (contains(items, frame.path)) home_frames_.push_back(std::move(frame));
        decoded_home_frames_.clear();
    }
    std::erase_if(home_frames_, [&](const auto& frame) { return !contains(items, frame.path); });
    if (home_frames_busy_.load() || stop_home_frames_.load()) return;
    if (home_frames_worker_.joinable()) {
        home_frames_worker_.join();
        // A frame may have arrived after draining the results above.
        std::lock_guard lock(home_frames_mutex_);
        if (!decoded_home_frames_.empty()) return;
    }

    std::vector<RecentVideo> requests;
    for (const auto& item : items)
        if (!contains(home_frames_, item.path) && !contains(requests, item.path)) requests.push_back(item);
    if (requests.empty()) return;

    home_frames_busy_ = true;
    home_frames_worker_ = std::thread([this, window = hwnd_, requests = std::move(requests)] {
        {
            ThumbDecoder decoder;
            for (const auto& item : requests) {
                if (stop_home_frames_.load()) break;
                HomeFrame result{item.path};
                if (supports_thumbnails(item.path)) {
                    if (auto frame = decoder.decode(item.path, item.position, 0, stop_home_frames_))
                        result.pixels = std::make_shared<const ThumbFrame>(std::move(*frame));
                }
                {
                    std::lock_guard lock(home_frames_mutex_);
                    decoded_home_frames_.push_back(std::move(result));
                }
                PostMessageW(window, kMsgHomeFrames, 0, 0);
            }
        }
        home_frames_busy_ = false;
        PostMessageW(window, kMsgHomeFrames, 0, 0);
    });
}

void OverlayWindow::draw_home(float w, float h) {
    using namespace D2D1;
    auto* dc = d2d_context_.Get();
    dc->Clear(ColorF(0x111119, .17f));
    ensure_glass_brushes();
    // Keep the header below the fixed toolbar. Only compact windows need smaller text.
    const float start = hud_.top_bar.bottom + 22.f;
    const float scale = std::min({1.f, w / 800.f, (h - start) / 412.f});
    if (scale <= 0 || !dwrite_factory_) return;
    const float width = std::min(1152.f, w * .9f / scale);
    const float left = (w - width * scale) * .5f;
    const float room = std::clamp(((h - start) / scale - 412.f) / 220.f, 0.f, 1.f);
    const float gap = std::lerp(16.f, 24.f, room);
    const float card_width = (width - 3 * gap) / 4;
    const float card_top = std::lerp(64.f, 96.f, room);
    const float card_height = std::lerp(100.f, 168.f, room);
    const float drop_top = card_top + card_height + std::lerp(74.f, 120.f, room);
    const float drop_height = std::lerp(144.f, 200.f, room);
    auto box = [&](float x, float y, float dx, float dy) {
        return RectF(left + x * scale, start + y * scale,
                     left + (x + dx) * scale, start + (y + dy) * scale);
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
    label(L"Продолжить просмотр", box(0,0,width-352,44), 32);
    home_url_ = box(width-336,0,168,44);
    home_file_ = box(width-156,0,156,44);
    glass(home_url_, 22, design_theme::home_link);
    draw_shadow(RoundedRect(home_file_, 22*scale, 22*scale), design_theme::home_link.shadow * scale,
                4*scale, ColorF(0x000000, .467f));
    dc->FillRoundedRectangle(RoundedRect(home_file_,22*scale,22*scale),white());
    draw_button_hover(home_url_, 22 * scale);
    draw_button_hover(home_file_, 22 * scale, true);
    label(L"Открыть ссылку",home_url_,14,true);
    label(L"Открыть файл",home_file_,14,true,true);

    refresh_home_frames();
    constexpr UINT32 first[] = {0xf3a46a,0x4fb3bf,0x8fbf6a,0xe07a9b};
    constexpr UINT32 last[] = {0x3b2a5e,0x0f2a4a,0x173826,0x2b1746};
    if (recent_.items().empty())
        label(L"Здесь появятся видео, которые вы начали смотреть", box(0,card_top,width,card_height),18,true);
    for (size_t i = 0; i < recent_.items().size(); ++i) {
        const auto& item = recent_.items()[i];
        const float x = (card_width + gap) * static_cast<float>(i);
        cards_[i] = box(x,card_top,card_width,card_height+50);
        const auto r = box(x,card_top,card_width,card_height);
        const auto shape = RoundedRect(r,18*scale,18*scale);
        // linear-gradient(63deg): from the lower left to the upper right corner.
        const float length = card_width*.89101f + card_height*.45399f;
        const auto reach = Point2F(.89101f*length/2*scale, -.45399f*length/2*scale);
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
        dc->DrawRoundedRectangle(shape,white(hover(cards_[i]) ? .9f : .16f));
        auto bar = box(x+12,card_top+card_height-14,card_width-24,4);
        dc->FillRoundedRectangle(RoundedRect(bar,2,2),white(.3f));
        bar.right = bar.left + (bar.right-bar.left)*static_cast<float>(item.position/item.duration);
        dc->FillRoundedRectangle(RoundedRect(bar,2,2),white());
        label(std::filesystem::path(item.path).stem().wstring(),box(x,card_top+card_height+10,card_width,19),14);
        label(std::format(L"Осталось {:.0f} мин",std::ceil((item.duration-item.position)/60)),
              box(x,card_top+card_height+32,card_width,17),12);
    }
    home_drop_ = box(0,drop_top,width,drop_height);
    glass(home_drop_, 32, design_theme::home_drop);
    constexpr D2D1_POINT_2F folder[] = {
        {627,550}, {627,532}, {630,529}, {637,529}, {640,532},
        {651,532}, {654,535}, {654,550}, {651,553}, {630,553}, {627,550}
    };
    const float center = drop_top + drop_height * .5f;
    auto point = [&](D2D1_POINT_2F p) {
        return Point2F(w * .5f + (p.x - 640) * scale, start + (center + p.y - 572) * scale);
    };
    for (size_t i = 1; i < std::size(folder); ++i)
        dc->DrawLine(point(folder[i-1]),point(folder[i]),white(),2*scale);
    label(L"Перетащите видео или папку",box(0,center-5,width,24),18,true);
    label(L"MP4, MKV, MOV, AVI",box(0,center+29,width,18),13,true);
}
