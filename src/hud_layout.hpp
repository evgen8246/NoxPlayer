#pragma once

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
    float speed_chip_width = 70.f;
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
