#pragma once

#include <cstdint>

namespace design_theme {

// Color and geometry values from the approved NoxPlayer theme.

// Shape of the highlight, as in the design editor.
enum class Sheen : std::uint8_t { Glass, Title };

struct Glass {
    std::uint32_t fill;
    float opacity;
    std::uint32_t rim;
    float rim_opacity;
    float shine;
    // Applied to the picture under the glass.
    float blur;
    float saturation;
    float brightness;
    float shadow;  // CSS blur radius: twice the standard deviation.
    Sheen sheen = Sheen::Glass;
    // Panels that open over text must not let its sharp outlines through.
    bool covers = false;
};

inline constexpr Glass top_bar{0x192033, .17f, 0xa8b8e4, .25f, .58f, 5.f, 1.78f, 1.12f, 30.f, Sheen::Title};
inline constexpr Glass hud{0x14141c, .17f, 0xffffff, .20f, .45f, 5.f, 1.78f, 1.12f, 24.f};
inline constexpr Glass hud_menu{0x14141c, .17f, 0xffffff, .20f, .58f, 5.f, 1.78f, 1.12f, 30.f};
inline constexpr Glass playlist{0x192033, .22f, 0xffffff, .30f, 0.f, 9.f, 1.78f, .95f, 30.f, Sheen::Glass, true};
// Tooltips and messages are not part of the theme and follow the playlist glass.
inline constexpr Glass hint{0x192033, .22f, 0xffffff, .20f, 0.f, 9.f, 1.78f, .95f, 0.f, Sheen::Glass, true};
inline constexpr Glass home_link{0xffffff, .17f, 0xffffff, .30f, .50f, 5.f, 1.78f, 1.12f, 30.f};
inline constexpr Glass home_drop{0xffffff, .03f, 0xffffff, .30f, .386f, 16.67f, 1.78f, 1.12f, 30.f};
inline constexpr Glass settings{0x111119, .54f, 0x42445b, 1.f, .44f, 18.f, 1.56f, 1.05f, 24.f, Sheen::Glass, true};
inline constexpr Glass url{0x111119, .22f, 0xffffff, .30f, 0.f, 9.f, 1.78f, .95f, 30.f, Sheen::Glass, true};

inline constexpr float top_height = 50.f;
inline constexpr float top_radius = 18.f;
inline constexpr float top_inset = 20.f;
inline constexpr float top_y = 16.f;
inline constexpr float top_button_width = 53.f;
inline constexpr float top_right_padding = 11.f;
// The theme centres 64-high capsules on a 50-high row. A narrow window keeps
// the capsules as high as the row, which leaves room for the timeline.
inline constexpr float hud_height = 50.f;
inline constexpr float hud_capsule = 64.f;
inline constexpr float hud_compact_width = 640.f;
inline constexpr float hud_bottom = 80.f;
inline constexpr float hud_width = 960.f;
inline constexpr float hud_font = 15.f;
inline constexpr float playlist_height = 670.f;
inline constexpr float playlist_width = 320.f;
inline constexpr float dialog_radius = 14.f;

} // namespace design_theme
