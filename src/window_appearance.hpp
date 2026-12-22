#pragma once
#include <windows.h>

inline constexpr int kPlayerCornerRadiusDip = 16;

void set_window_corners(HWND window, int radius_dip);
INT_PTR style_player_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp,
                             const RECT* anchor = nullptr);
