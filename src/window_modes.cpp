#include "window_modes.hpp"

#include <algorithm>

bool WindowModes::normal_bounds(HWND hwnd, RECT& bounds) const {
    WINDOWPLACEMENT placement = restore_;
    if (mode_ == Mode::Windowed && !GetWindowPlacement(hwnd, &placement)) return false;
    bounds = placement.rcNormalPosition;
    return true;
}

bool WindowModes::enter_pip(HWND hwnd, Mode target, const RECT& work) {
    if (target == Mode::Windowed || target == Mode::Fullscreen) return false;
    if (mode_ != Mode::Windowed || !GetWindowPlacement(hwnd, &restore_)) return false;
    mode_ = target;
    if (IsZoomed(hwnd) || IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
    const UINT dpi = GetDpiForWindow(hwnd);
    const int margin = MulDiv(16, dpi, 96);
    const int width = std::min(MulDiv(480, dpi, 96), static_cast<int>(work.right - work.left));
    const int height = std::min(MulDiv(270, dpi, 96), static_cast<int>(work.bottom - work.top));
    if (!SetWindowPos(hwnd, HWND_TOPMOST,
                     std::max(work.left, work.right - width - margin),
                     std::max(work.top, work.bottom - height - margin), width, height,
                     SWP_NOACTIVATE)) {
        mode_ = Mode::Windowed;
        SetWindowPlacement(hwnd, &restore_);
        return false;
    }
    return true;
}

bool WindowModes::leave_pip(HWND hwnd, bool minimize) {
    if (!pip()) return false;
    WINDOWPLACEMENT placement = restore_;
    if (minimize) {
        if (placement.showCmd == SW_SHOWMAXIMIZED) placement.flags |= WPF_RESTORETOMAXIMIZED;
        placement.showCmd = SW_SHOWMINNOACTIVE;
    }
    const auto previous = mode_;
    mode_ = Mode::Windowed;
    if (SetWindowPlacement(hwnd, &placement)) return true;
    mode_ = previous;
    return false;
}

bool WindowModes::toggle_fullscreen(HWND hwnd) {
    if (pip()) return false;
    const DWORD style = static_cast<DWORD>(GetWindowLongW(hwnd, GWL_STYLE));

    if (!fullscreen()) {
        if (!GetWindowPlacement(hwnd, &restore_)) return false;
        MONITORINFO mi{sizeof(mi)};
        if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY), &mi)) return false;

        mode_ = Mode::Fullscreen;
        if (!SetWindowLongW(hwnd, GWL_STYLE, style & ~WS_OVERLAPPEDWINDOW)) {
            mode_ = Mode::Windowed;
            return false;
        }
        if (!SetWindowPos(hwnd, HWND_TOP,
                     mi.rcMonitor.left, mi.rcMonitor.top,
                     mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top,
                     SWP_NOOWNERZORDER | SWP_FRAMECHANGED)) {
            mode_ = Mode::Windowed;
            SetWindowLongW(hwnd, GWL_STYLE, style);
            SetWindowPlacement(hwnd, &restore_);
            return false;
        }
    } else {
        mode_ = Mode::Windowed;
        const DWORD restored_style = style | WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU;
        if (!SetWindowLongW(hwnd, GWL_STYLE, restored_style)) {
            mode_ = Mode::Fullscreen;
            return false;
        }
        if (restore_.showCmd == SW_SHOWMAXIMIZED) {
            ShowWindow(hwnd, SW_MAXIMIZE);
            // The window never stopped being maximized, so Windows keeps the
            // fullscreen size unless it is moved back to the work area.
            MONITORINFO mi{sizeof(mi)};
            if (GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) {
                SetWindowPos(hwnd, nullptr, mi.rcWork.left, mi.rcWork.top,
                             mi.rcWork.right - mi.rcWork.left, mi.rcWork.bottom - mi.rcWork.top,
                             SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
            }
        } else {
            // Placement uses workspace coordinates, so it must be restored with
            // SetWindowPlacement: SetWindowPos shifts the window when the
            // taskbar is on the top or left edge.
            if (!SetWindowPlacement(hwnd, &restore_)) {
                mode_ = Mode::Fullscreen;
                SetWindowLongW(hwnd, GWL_STYLE, style);
                return false;
            }
        }
        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
    }
    return true;
}
