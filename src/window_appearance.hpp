#pragma once
#include <windows.h>


class OverlayWindow;

// Lets player dialogs show the blurred player behind them. Keep it alive while
// a dialog is open.
class DialogGlass {
public:
    explicit DialogGlass(OverlayWindow& overlay);
    ~DialogGlass();
    DialogGlass(const DialogGlass&) = delete;
    DialogGlass& operator=(const DialogGlass&) = delete;
};

void set_window_corners(HWND window, bool rounded);
INT_PTR style_player_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp,
                             const RECT* anchor = nullptr);
