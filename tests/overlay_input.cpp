#ifdef NDEBUG
#undef NDEBUG
#endif

#include "overlay_window.hpp"

#include <cassert>
#include <cmath>

// Send the entire gesture on the HUD thread. Cross-process PostMessage can
// interleave WM_MOUSELEAVE when the physical pointer is outside the test window.
static void check_volume(bool pip) {
    const int width = pip ? 480 : 960;
    const int height = pip ? 270 : 600;
    const auto instance = GetModuleHandleW(nullptr);
    const auto owner = CreateWindowW(L"STATIC", L"", WS_POPUP, 0, 0, width, height,
                                     nullptr, nullptr, instance, nullptr);
    assert(owner);
    PlaybackState state;
    PlaylistModel playlist;
    RecentVideos history;
    OverlayWindow overlay(state, playlist, history);
    assert(overlay.create(instance, owner));
    overlay.set_home(false);
    overlay.update_state(false, false, pip);
    overlay.sync_bounds_to_owner();

    const HWND window = overlay.hwnd();
    const float scale = GetDpiForWindow(window) / 96.f;
    const auto hud = compute_hud_layout({width / scale, height / scale, pip});
    const float x = (hud.vol_btn.left + hud.vol_btn.right) * 0.5f;
    const float middle = (hud.vol_track.top + hud.vol_track.bottom) * 0.5f;
    const auto mouse = [&](UINT message, float px, float py, WPARAM buttons = 0) {
        SendMessageW(window, message, buttons, MAKELPARAM(std::lround(px * scale), std::lround(py * scale)));
    };
    double level = 37;
    overlay.on_set_volume = [&](double value) { level = value; };
    const auto press = [&] {
        mouse(WM_MOUSEMOVE, x, (hud.vol_btn.top + hud.vol_btn.bottom) * 0.5f);
        mouse(WM_MOUSEMOVE, x, hud.vol_popover.bottom + 4.f);
        mouse(WM_LBUTTONDOWN, x, middle, MK_LBUTTON);
        assert(GetCapture() == window);
        assert(std::abs(level - 75) <= 1);
    };

    press();
    mouse(WM_MOUSEMOVE, x - 40, hud.vol_track.top - 10, MK_LBUTTON);
    assert(level == 150 && overlay.is_cursor_over_controls());
    SendMessageW(window, WM_MOUSELEAVE, 0, 0);
    assert(overlay.is_cursor_over_controls());
    mouse(WM_LBUTTONUP, x - 40, hud.vol_track.bottom + 10);
    assert(level == 0 && !GetCapture() && !overlay.is_cursor_over_controls());

    press();
    SetCapture(owner);
    mouse(WM_LBUTTONUP, x, hud.vol_track.top);
    assert(GetCapture() == owner && std::abs(level - 75) <= 1);
    ReleaseCapture();
    press();
    overlay.set_hud_visible(false);
    assert(!GetCapture());

    overlay.destroy();
    DestroyWindow(owner);
}

int main() {
    check_volume(false);
    check_volume(true);
}
