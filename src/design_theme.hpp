#pragma once

#include <cstdint>

namespace design_theme {

// Color and geometry values from the approved NoxPlayer theme.
struct Glass {
    std::uint32_t fill;
    float opacity;
    std::uint32_t rim;
    float rim_opacity;
    float shine;
};

inline constexpr Glass top_bar{0x192033, .17f, 0xa8b8e4, .50f, .58f};
inline constexpr Glass hud{0x14141c, .17f, 0xffffff, .28f, .58f};
inline constexpr Glass playlist{0x192033, .22f, 0xffffff, .30f, 0.f};
inline constexpr Glass home_link{0xffffff, .17f, 0xffffff, .30f, .50f};
inline constexpr Glass home_drop{0xffffff, .17f, 0xffffff, .30f, .21f};

inline constexpr float top_width = 1240.f;
inline constexpr float top_height = 50.f;
inline constexpr float top_radius = 18.07f;
inline constexpr float top_inset = 20.f;
inline constexpr float top_y = 16.f;
inline constexpr float top_button_width = 53.f;
inline constexpr float top_right_padding = 11.f;
inline constexpr float hud_height = 50.f;
inline constexpr float hud_bottom = 80.f;
inline constexpr float hud_width = 960.f;
inline constexpr float playlist_height = 670.f;
inline constexpr float playlist_width = 320.f;

} // namespace design_theme
