#pragma once

#include <windows.h>

// Win32 sends resize messages synchronously. Publish the target mode before moving.
class WindowModes {
public:
    enum class Mode { Windowed, Fullscreen, ManualPip, AutoPip, AutoPipFromFullscreen };

    bool fullscreen() const { return mode_ == Mode::Fullscreen; }
    bool automatic() const { return mode_ == Mode::AutoPip || mode_ == Mode::AutoPipFromFullscreen; }
    bool pip() const { return mode_ == Mode::ManualPip || automatic(); }
    bool restore_fullscreen() const { return mode_ == Mode::AutoPipFromFullscreen; }

    bool toggle_fullscreen(HWND hwnd);
    bool enter_pip(HWND hwnd, Mode target, const RECT& work);
    bool leave_pip(HWND hwnd, bool minimize);
    bool normal_bounds(HWND hwnd, RECT& bounds) const;

private:
    Mode mode_ = Mode::Windowed;
    WINDOWPLACEMENT restore_{sizeof(WINDOWPLACEMENT)};
};
