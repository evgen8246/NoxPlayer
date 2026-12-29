#pragma once

#include <cstddef>
#include "playlist_viewport.hpp"

#ifdef _WIN32
#include <d2d1.h>
using UiRect = D2D1_RECT_F;
#else
struct UiRect { float left, top, right, bottom; };
#endif

// HUD geometry in DIPs. Pure, so it can be tested without a window or Direct2D.
struct HudInput {
    float width = 0.f;
    float height = 0.f;
    bool pip = false;
    bool fullscreen = false;
    bool maximized = false;
};

// Controls that the current mode does not show stay empty.
struct HudLayout {
    UiRect top_bar{};
    UiRect playlist_btn{};
    UiRect url_btn{};
    UiRect settings_btn{};
    UiRect win_buttons[3]{};  // minimize, maximize/restore, close
    UiRect play_capsule{};
    UiRect scrub_capsule{};
    UiRect ctl_capsule{};
    UiRect speed_chip{};
    UiRect av_btn{};
    UiRect ai_btn{};
    UiRect vol_btn{};
    UiRect fs_btn{};
    UiRect pip_close_btn{};
    UiRect vol_popover{};
    UiRect vol_track{};
};

HudLayout compute_hud_layout(const HudInput& input);

struct HomeCardLayout {
    UiRect bounds{}, frame{}, progress{}, title{}, remaining{};
};

struct HomeLayout {
    float scale{};
    UiRect heading{}, url{}, file{}, empty_row{}, drop{}, prompt{}, formats{};
    HomeCardLayout cards[4]{};
};

HomeLayout compute_home_layout(float w, float h, float toolbar_bottom);

enum class HudButton {
    None, Playlist, Url, Settings, Minimize, Maximize, Close,
    HomeUrl, File, Drop, Card, Add, Clear, Row,
    ClosePip, Play, Speed, Tracks, Upscaler, Volume, Fullscreen
};

struct HudTarget {
    HudButton button{};
    std::size_t index{};
    bool operator==(const HudTarget&) const = default;
};

HudButton top_button_at(const HudLayout& hud, float x, float y);
HudButton playback_button_at(const HudLayout& hud, float x, float y);
HudTarget home_target_at(const HomeLayout& home, std::size_t count, float x, float y);

struct PlaylistLayout {
    UiRect panel{}, clip{}, add{}, clear{};
    PlaylistViewport viewport;
    float opacity{};
    HudTarget target_at(float x, float y) const;
};

PlaylistLayout compute_playlist_layout(float width, float height, float controls_top,
                                       float progress, std::size_t count, float scroll);

struct PopupTransform {
    float scale, pivot_x, pivot_y, offset_y;
    UiRect map(UiRect rect) const;
};
