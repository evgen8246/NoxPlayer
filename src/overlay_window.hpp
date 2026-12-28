#pragma once

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1_1.h>
#include <dcomp.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <thread>
#include <atomic>
#include <mutex>
#include <vector>

#include "backdrop_capture.hpp"
#include "recent.hpp"
#include "playback_state.hpp"
#include "design_theme.hpp"
#include "hud_layout.hpp"
#include "overlay_frame.hpp"
#include "playlist_model.hpp"
#include "playlist_viewport.hpp"
#include "scrub_throttle.hpp"
#include "thumb_cache.hpp"


enum class ActivePopupMenu : uint8_t {
    None = 0,
    Speed,
    AudioSubtitles,
    Upscaler
};

enum class PopupAction { Speed, Audio, Subtitles, AddSubtitle, Upscaler, Quality };

struct PopupRowHit {
    PopupAction action;
    double speed;
    int64_t track_id;
    D2D1_RECT_F rect;
};

class OverlayWindow {
public:
    // The models outlive the overlay and are updated on the UI thread.
    OverlayWindow(const PlaybackState& state, const PlaylistModel& playlist, const RecentVideos& history)
        : state_(state), playlist_(playlist), recent_(history) {}
    ~OverlayWindow();

    OverlayWindow(const OverlayWindow&) = delete;
    OverlayWindow& operator=(const OverlayWindow&) = delete;

    bool create(HINSTANCE hInstance, HWND owner_hwnd);
    void begin_graphics(UINT ready_message);
    void finish_graphics();
    void ensure_factories();
    void destroy();
    void sync_bounds_to_owner();
    void set_dpi(float dpi);

    void update_state(bool fullscreen, bool maximized, bool pip = false);
    void set_upscaler_preset(int preset) { upscaler_preset_ = preset; }
    void set_hud_visible(bool visible);
    void set_home(bool visible);
    void enable_home_frames();
    bool is_home() const { return home_; }
    bool is_hud_visible() const { return hud_visible_; }
    bool is_cursor_over_controls() const;
    bool has_open_popup() const { return active_popup_ != ActivePopupMenu::None || playlist_open_; }

    void set_playlist_open(bool open);
    void toggle_playlist();
    bool is_playlist_open() const { return playlist_open_; }

    void show_osd(const std::wstring& text, UINT duration_ms = 1200);
    void set_preview_thumbnail(ThumbFramePtr frame);
    void refresh_preview_thumbnail();
    void clear_preview_thumbnail();
    void invalidate_visual_cache();
    void finish_scrubbing(bool release_capture);
    void render();
    void render_frame();
    void apply_dpi(float dpi);

    // The modal dialog shown over the player, or null. Redraws the overlay.
    void set_dialog(HWND dialog, const design_theme::Glass& glass);
    // Fills top-down BGRA rows with the glass that belongs behind the dialog.
    bool copy_dialog_backdrop(SIZE size, std::uint32_t* pixels);
    std::function<void()> on_dialog_backdrop;

    HWND hwnd() const { return hwnd_; }

    std::function<void()> on_toggle_play;
    std::function<void(double frac, ScrubPhase phase)> on_seek_fraction;
    std::function<void(double seconds)> on_request_thumbnail;
    std::function<void(double speed)> on_select_speed;
    std::function<void(int64_t id)> on_select_audio;
    std::function<void(int64_t id)> on_select_sub;
    std::function<void()> on_add_sub_file;
    std::function<void(int preset)> on_select_upscaler;
    std::function<void(size_t index)> on_select_quality;
    std::function<void(const std::wstring&)> on_recent;
    std::function<void()> on_open_file;
    std::function<void(bool home_button)> on_open_url;
    RECT url_anchor(bool home_button) const;
    std::function<void()> on_open_settings;
    std::function<void()> on_toggle_mute;
    std::function<void(double volume)> on_set_volume;
    std::function<void()> on_toggle_fullscreen;
    std::function<void()> on_exit_pip;
    std::function<void()> on_close_pip;
    std::function<void()> on_minimize;
    std::function<void()> on_maximize_restore;
    std::function<void()> on_close;
    std::function<void(size_t index)> on_select_playlist_item;
    std::function<void()> on_add_playlist_files;
    std::function<void()> on_clear_playlist;
    std::function<void()> on_user_activity;
    std::function<void()> on_pointer_move;
    std::function<void(POINT screen_pt)> on_context_menu;

private:
    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    static bool pt_in_rect(const D2D1_RECT_F& r, float x, float y) {
        return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
    }

    LRESULT handle_message(UINT msg, WPARAM wp, LPARAM lp);

    // Input, one handler per message (overlay_input.cpp).
    bool on_timer(UINT_PTR timer);
    void on_mouse_move(D2D1_POINT_2F point);
    void on_mouse_leave();
    bool on_double_click(D2D1_POINT_2F point);
    void on_button_down(D2D1_POINT_2F point);
    void on_button_up(D2D1_POINT_2F point);
    void on_capture_lost();
    bool scroll_under_cursor(WPARAM wp);
    bool set_resize_cursor() const;

    // Each returns true when it consumed the click.
    bool click_playlist(float x, float y);
    bool click_popup(float x, float y);
    bool click_volume_popover(float x, float y);
    bool click_top_bar_button(float x, float y);
    bool click_controls(float x, float y);
    void click_home(float x, float y);

    D2D1_POINT_2F client_dip(LPARAM lp) const;
    int popup_row_at(float x, float y) const;
    void request_thumbnail_at(double fraction);
    void begin_scrubbing(float x);
    void drag_owner(int hit);
    void schedule_video_click();

    bool ensure_device_resources();
    bool create_device_resources();
    bool attach_back_buffer();
    void release_device_resources();
    void release_window_bitmaps();
    void ensure_glass_brushes();
    void release_glass_brushes();
    void resize_swap_chain(UINT width, UINT height);

    void set_popup_menu(ActivePopupMenu menu);
    void activate_popup_row(PopupRowHit row);
    bool over_scrubber(float x, float y) const;
    void start_animation();
    void step_animation();

    void layout_hud(float dip_w, float dip_h);
    void draw_home(float width, float height);
    void load_home_logo();
    static constexpr UINT kMsgHomeFrames = WM_APP + 1;
    struct HomeFrame {
        std::wstring path;
        ThumbFramePtr pixels;
        Microsoft::WRL::ComPtr<ID2D1Bitmap1> bitmap;
    };
    void refresh_home_frames();
    std::vector<HomeFrame> home_frames_;
    std::vector<HomeFrame> decoded_home_frames_;
    std::mutex home_frames_mutex_;
    std::thread home_frames_worker_;
    bool home_frames_enabled_ = false;
    std::atomic_bool stop_home_frames_{false};
    std::atomic_bool home_frames_busy_{false};

    D2D1_RECT_F home_file_{}, home_url_{}, home_drop_{}, cards_[4]{};
    void draw_top_bar();
    void draw_button_hover(const D2D1_RECT_F& rect, float radius, bool light = false);
    // Glass (overlay_glass.cpp)
    bool ensure_glass_resources();
    bool update_backdrop();
    void stop_backdrop();
    void collect_backdrop(const D2D1_RECT_F& area);
    void fill_backdrop(const D2D1_ROUNDED_RECT& shape, const design_theme::Glass& glass,
                       float alpha, D2D1_POINT_2F offset);
    void draw_shadow(const D2D1_ROUNDED_RECT& shape, float size, float drop, const D2D1_COLOR_F& color);
    void draw_glass_shadow(const D2D1_RECT_F& rect, float radius,
                           const design_theme::Glass& glass, float alpha);
    void draw_glass_tint(const D2D1_RECT_F& rect, float radius,
                         const design_theme::Glass& glass, float alpha);
    D2D1_RECT_F dialog_rect() const;
    void draw_themed_glass(const D2D1_RECT_F& rect, float radius,
                           const design_theme::Glass& glass, float alpha = 1.f);
    design_theme::Glass hud_glass() const;
    void draw_play_capsule();
    void draw_scrubber_capsule();
    void draw_controls_capsule();
    void draw_volume_popover();
    double volume_from_y(float dip_y) const;
    bool over_volume_area(float dip_x, float dip_y) const;
    void draw_timeline_tooltip(float dip_w);
    void draw_popup_menus(float dip_w);
    void draw_playlist_drawer(float dip_w, float dip_h);
    void draw_button_tooltip(float dip_w, float dip_h);
    void draw_osd(float dip_w);

    double fraction_from_x(float dip_x) const;
    int hit_test_resize_border(float dip_x, float dip_y) const;
    int hover_target_id(float x, float y) const;
    std::wstring chapter_title_at(double seconds) const;

    static constexpr UINT_PTR kTimerOsdHide     = 42;
    static constexpr UINT_PTR kTimerVideoClick = 43;
    static constexpr UINT_PTR kTimerBackdrop    = 44;

    static constexpr float kCapsuleRadius       = 32.0f;
    static constexpr float kSpeedMenuWidth      = 184.0f;
    static constexpr float kSpeedMenuHeight     = 244.0f;
    static constexpr float kAvMenuWidth         = 232.0f;
    static constexpr float kMenuRadius          = 24.0f;
    static constexpr float kPlaylistWidth       = design_theme::playlist_width;

    HWND hwnd_ = nullptr;
    HWND owner_hwnd_ = nullptr;
    float dpi_ = 96.0f;
    OverlayFrame frame_;
    UINT pixel_w_ = 1;
    UINT pixel_h_ = 1;
    struct DecodedLogo {
        UINT width = 0;
        UINT height = 0;
        std::vector<BYTE> bgra;
    };
    struct HomeFontEntry {
        float size = 0.0f;
        bool center = false;
        Microsoft::WRL::ComPtr<IDWriteTextFormat> format;
    };
    std::thread device_worker_;
    Microsoft::WRL::ComPtr<ID3D11Device> prepared_device_;
    DecodedLogo prepared_logo_;
    std::vector<HomeFontEntry> home_fonts_;
    float home_font_scale_ = -1.0f;
    bool window_shown_ = false;
    bool home_ = true;
    bool hud_visible_ = true;

    const PlaybackState& state_;
    const PlaylistModel& playlist_;
    const RecentVideos& recent_;
    std::optional<size_t> home_card_at(float x, float y) const;
    bool fullscreen_ = false;
    bool maximized_ = false;
    bool pip_ = false;
    int upscaler_preset_ = 0;

    bool scrubbing_ = false;
    bool progress_hovered_ = false;
    bool vol_hovered_ = false;
    bool vol_dragging_ = false;
    std::optional<POINT> pip_drag_origin_;
    double scrub_fraction_ = 0.0;
    double hover_fraction_ = 0.0;
    float hover_x_dip_ = 0.0f;
    bool tracking_mouse_ = false;
    D2D1_POINT_2F cursor_dip_{-1000.0f, -1000.0f};

    ActivePopupMenu active_popup_       = ActivePopupMenu::None;
    ActivePopupMenu target_popup_       = ActivePopupMenu::None;
    float           popup_anim_progress_= 0.0f;
    float           popup_scroll_y_     = 0.0f;
    int             hovered_popup_row_  = -1;
    bool            animating_          = false;
    // Time of the last animation frame; empty until the first one is drawn.
    std::optional<std::chrono::steady_clock::time_point> animation_time_;
    float           scrub_thumb_expand_ = 0.0f;

    // Боковая панель плейлиста
    bool  playlist_open_          = false;
    float playlist_anim_progress_ = 0.0f;
    float playlist_scroll_y_      = 0.0f;
    PlaylistViewport playlist_viewport_;

    std::wstring osd_text_;
    bool osd_visible_ = false;

    HudLayout hud_;
    D2D1_RECT_F track_rect_{};  // Depends on the time labels, so draw sets it.
    D2D1_RECT_F popup_rect_{};
    D2D1_RECT_F playlist_panel_rect_{};
    D2D1_RECT_F playlist_add_btn_rect_{};
    D2D1_RECT_F playlist_clear_btn_rect_{};
    std::vector<PopupRowHit> popup_rows_;
    std::optional<size_t> playlist_row_at(float x, float y) const;

    // GPU / D2D / DirectComposition / DirectWrite
    Microsoft::WRL::ComPtr<ID3D11Device> d3d_device_;
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgi_device_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swap_chain_;
    Microsoft::WRL::ComPtr<ID2D1Factory1> d2d_factory_;
    Microsoft::WRL::ComPtr<ID2D1Device> d2d_device_;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> d2d_context_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> target_bitmap_;
    // The overlay is drawn into scene_ so that glass can sample what is already
    // there. under_ holds that sample together with the video below it.
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> scene_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> under_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> video_frame_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> panel_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> panel_copy_;
    Microsoft::WRL::ComPtr<ID2D1Effect> blur_;
    Microsoft::WRL::ComPtr<ID2D1Effect> tone_;
    Microsoft::WRL::ComPtr<ID2D1Effect> shadow_;
    BackdropCapture capture_;
    bool capture_failed_ = false;
    ULONGLONG capture_started_ = 0;
    HWND dialog_ = nullptr;
    design_theme::Glass dialog_glass_ = design_theme::settings;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> home_logo_;
    Microsoft::WRL::ComPtr<IDCompositionDevice> dcomp_device_;
    Microsoft::WRL::ComPtr<IDCompositionTarget> dcomp_target_;
    Microsoft::WRL::ComPtr<IDCompositionVisual> dcomp_visual_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_factory_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> text_format_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> title_format_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> brand_format_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> badge_format_;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> hud_format_;
    std::wstring elapsed_text_;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> elapsed_layout_;
    std::wstring remain_text_;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> remain_layout_;
    std::wstring hover_label_text_;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> hover_label_layout_;
    float hover_label_width_ = 88.0f;
    const wchar_t* tooltip_text_ = nullptr;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> tooltip_layout_;
    float tooltip_width_ = 0.0f;
    Microsoft::WRL::ComPtr<IDWriteTextFormat> osd_format_;

    // Кэшированные кисти
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> glass_chip_active_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> glass_hover_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> glass_divider_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> track_bg_brush_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> track_cache_brush_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> track_fg_brush_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> thumb_fill_brush_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> text_white_brush_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> text_muted_brush_;
    Microsoft::WRL::ComPtr<ID2D1SolidColorBrush> theme_brush_;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> title_sheen_;
    Microsoft::WRL::ComPtr<ID2D1RadialGradientBrush> glass_sheen_;

    // Кэш миниатюры таймлайна и иконки
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> preview_bitmap_;
    ThumbFramePtr preview_frame_;
    float preview_aspect_ = 16.0f / 9.0f;
};
