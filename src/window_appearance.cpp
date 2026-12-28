#include "window_appearance.hpp"
#include "overlay_window.hpp"
#include "../resources/resource.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <commctrl.h>
#include <dwmapi.h>
#include <objidl.h>
#include <windowsx.h>
#include <uxtheme.h>

// GDI+ headers expect the min and max macros that NOMINMAX removes.
namespace Gdiplus {
using std::max;
using std::min;
}
#include <gdiplus.h>

void set_window_corners(HWND window, bool rounded) {
    constexpr int kRadiusDip = 16;
    RECT bounds{};
    if (!GetWindowRect(window, &bounds)) return;
    HRGN current = CreateRectRgn(0, 0, 0, 0);
    const bool clipped = current && GetWindowRgn(window, current) != ERROR;
    if (!rounded) {
        if (clipped) SetWindowRgn(window, nullptr, TRUE);
    } else {
        const UINT dpi = GetDpiForWindow(window);
        const int diameter = MulDiv(2 * kRadiusDip, dpi ? dpi : 96, 96);
        HRGN region = CreateRoundRectRgn(0, 0, bounds.right - bounds.left + 1,
                                        bounds.bottom - bounds.top + 1, diameter, diameter);
        if (region && ((clipped && EqualRgn(current, region)) || !SetWindowRgn(window, region, TRUE)))
            DeleteObject(region);
    }
    if (current) DeleteObject(current);
}

namespace {
using namespace design_theme;

constexpr COLORREF text = RGB(247, 247, 252);
constexpr COLORREF disabled_text = RGB(135, 135, 151);
constexpr COLORREF surface = RGB(17, 17, 25);
// Mixtures from the design editor: 18% of the field colour over the surface,
// 78% of the field border and 65% of the accent with the text colour.
constexpr COLORREF control_fill = RGB(40, 40, 50);
constexpr COLORREF control_edge = RGB(134, 136, 165);
constexpr COLORREF control_highlight = RGB(202, 211, 254);

// The single modal dialog on screen: the glass behind its controls.
struct DialogPanel {
    HWND window = nullptr;
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    std::uint32_t* pixels = nullptr;
    SIZE size{};
    HFONT title_font = nullptr;
    HWND edits[4]{};
    RECT edit_frames[4]{};
    int edit_count = 0;
};
DialogPanel panel;
OverlayWindow* dialog_overlay = nullptr;

HBRUSH control_brush() {
    static const HBRUSH brush = CreateSolidBrush(control_fill);
    return brush;
}

int scaled(HWND window, int dip) {
    const UINT dpi = GetDpiForWindow(window);
    return MulDiv(dip, dpi ? static_cast<int>(dpi) : 96, 96);
}

Gdiplus::Color solid(COLORREF color, BYTE alpha = 255) {
    return {alpha, GetRValue(color), GetGValue(color), GetBValue(color)};
}

void round_path(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius) {
    const float d = std::min({radius * 2.f, r.Width, r.Height});
    path.AddArc(r.X, r.Y, d, d, 180.f, 90.f);
    path.AddArc(r.GetRight() - d, r.Y, d, d, 270.f, 90.f);
    path.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0.f, 90.f);
    path.AddArc(r.X, r.GetBottom() - d, d, d, 90.f, 90.f);
    path.CloseFigure();
}

enum class Fill { Field, Control, Primary };

// A rounded control face with a one pixel border.
void draw_face(HDC dc, const RECT& bounds, float radius, Fill fill, bool highlighted, bool focused) {
    Gdiplus::Graphics graphics(dc);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    const Gdiplus::RectF r(bounds.left + .5f, bounds.top + .5f,
                           static_cast<float>(bounds.right - bounds.left) - 1.f,
                           static_cast<float>(bounds.bottom - bounds.top) - 1.f);
    Gdiplus::GraphicsPath path;
    round_path(path, r, radius);
    if (fill == Fill::Primary) {
        const Gdiplus::LinearGradientBrush brush(r, solid(highlighted ? control_highlight : text),
                                                 solid(control_highlight), 55.f);
        graphics.FillPath(&brush, &path);
    } else {
        const Gdiplus::SolidBrush brush(solid(control_fill));
        graphics.FillPath(&brush, &path);
        // Input fields stay flat: the edit control paints its own solid background.
        if (fill == Fill::Control) {
            const BYTE light = highlighted ? 64 : 31;
            const Gdiplus::LinearGradientBrush sheen(r, solid(RGB(255, 255, 255), light),
                                                     solid(RGB(255, 255, 255), 0), 60.f);
            graphics.FillPath(&sheen, &path);
        }
    }
    const Gdiplus::Pen edge(solid(fill == Fill::Primary || focused || highlighted ? control_highlight
                                                                                : control_edge),
                            focused ? 2.f : 1.f);
    graphics.DrawPath(&edge, &path);
}

void release_panel_bitmap() {
    if (panel.dc) {
        SelectObject(panel.dc, panel.previous);
        DeleteDC(panel.dc);
    }
    if (panel.bitmap) DeleteObject(panel.bitmap);
    panel.dc = nullptr;
    panel.bitmap = nullptr;
    panel.pixels = nullptr;
    panel.size = {};
}

bool ensure_panel_bitmap(SIZE size) {
    if (panel.pixels && panel.size.cx == size.cx && panel.size.cy == size.cy) return true;
    release_panel_bitmap();
    BITMAPINFO info{};
    info.bmiHeader = {sizeof(info.bmiHeader), size.cx, -size.cy, 1, 32, BI_RGB};
    void* bits = nullptr;
    panel.dc = CreateCompatibleDC(nullptr);
    panel.bitmap = CreateDIBSection(nullptr, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!panel.dc || !panel.bitmap) {
        if (panel.dc) DeleteDC(panel.dc);
        panel.dc = nullptr;
        release_panel_bitmap();
        return false;
    }
    panel.previous = SelectObject(panel.dc, panel.bitmap);
    panel.pixels = static_cast<std::uint32_t*>(bits);
    panel.size = size;
    return true;
}

// Draws a control off screen, over its part of the panel, and shows it at once.
template<class Draw>
LRESULT paint_over_panel(HWND control, UINT message, WPARAM wp, Draw draw) {
    PAINTSTRUCT ps{};
    HDC target = message == WM_PAINT ? BeginPaint(control, &ps) : reinterpret_cast<HDC>(wp);
    RECT r{};
    GetClientRect(control, &r);
    HDC dc = CreateCompatibleDC(target);
    HBITMAP bitmap = CreateCompatibleBitmap(target, std::max(1L, r.right), std::max(1L, r.bottom));
    if (dc && bitmap) {
        const auto previous = SelectObject(dc, bitmap);
        POINT origin{};
        MapWindowPoints(control, GetParent(control), &origin, 1);
        if (panel.dc) BitBlt(dc, 0, 0, r.right, r.bottom, panel.dc, origin.x, origin.y, SRCCOPY);
        const auto font = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0)));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, IsWindowEnabled(control) ? text : disabled_text);
        draw(dc, r);
        GdiFlush();
        BitBlt(target, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, font);
        SelectObject(dc, previous);
    }
    if (bitmap) DeleteObject(bitmap);
    if (dc) DeleteDC(dc);
    if (message == WM_PAINT) EndPaint(control, &ps);
    return 0;
}

// Standard controls also draw outside WM_PAINT when their state changes.
LRESULT forward_and_repaint(HWND control, UINT message, WPARAM wp, LPARAM lp) {
    const auto result = DefSubclassProc(control, message, wp, lp);
    switch (message) {
        case BM_SETCHECK: case BM_SETSTATE: case BM_SETSTYLE:
        case CB_SETCURSEL: case WM_SETTEXT:
        case WM_SETFOCUS: case WM_KILLFOCUS: case WM_ENABLE:
        case WM_UPDATEUISTATE: case WM_MOUSELEAVE: case WM_CAPTURECHANGED:
            InvalidateRect(control, nullptr, FALSE);
    }
    return result;
}

bool shows_focus(HWND control) {
    return GetFocus() == control && !(SendMessageW(control, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS);
}

LRESULT CALLBACK paint_button(HWND button, UINT message, WPARAM wp, LPARAM lp,
                              UINT_PTR id, DWORD_PTR is_toggle) {
    if (message == WM_NCDESTROY) RemoveWindowSubclass(button, paint_button, id);
    if (message == WM_ERASEBKGND) return TRUE;
    if (message != WM_PAINT && message != WM_PRINTCLIENT)
        return forward_and_repaint(button, message, wp, lp);

    return paint_over_panel(button, message, wp, [&](HDC dc, RECT r) {
        const bool primary = GetDlgCtrlID(button) == IDOK || GetDlgCtrlID(button) == IDC_UPDATE_INSTALL;
        const auto state = SendMessageW(button, BM_GETSTATE, 0, 0);
        const bool pressed = (state & BST_PUSHED) != 0;
        const bool checked = is_toggle && (state & BST_CHECKED);
        const bool focused = shows_focus(button);
        if (is_toggle) {
            const int height = scaled(button, 16);
            const int left = scaled(button, 4);
            const int top = (r.bottom - height) / 2;
            const RECT track{left, top, left + scaled(button, 30), top + height};
            draw_face(dc, track, height * .5f, checked ? Fill::Primary : Fill::Control, pressed, focused);
            const float knob = static_cast<float>(scaled(button, 10));
            const float inset = (height - knob) * .5f;
            Gdiplus::Graphics graphics(dc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
            const Gdiplus::SolidBrush brush(solid(checked ? surface : text));
            graphics.FillEllipse(&brush, checked ? track.right - inset - knob : track.left + inset,
                                 track.top + inset, knob, knob);
            r.left = track.right + scaled(button, 9);
        } else {
            draw_face(dc, r, static_cast<float>(scaled(button, 12)), primary ? Fill::Primary : Fill::Control,
                      pressed, focused);
        }
        if (GetDlgCtrlID(button) == IDC_PLAYER_DIALOG_CLOSE) {
            const float x = r.right * .5f, y = r.bottom * .5f;
            const float arm = scaled(button, 9) * .354f;
            Gdiplus::Graphics graphics(dc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            const Gdiplus::Pen pen(solid(text), 1.5f * GetDpiForWindow(button) / 96.f);
            graphics.DrawLine(&pen, x - arm, y - arm, x + arm, y + arm);
            graphics.DrawLine(&pen, x + arm, y - arm, x - arm, y + arm);
            return;
        }
        if (primary) SetTextColor(dc, surface);
        wchar_t label[256]{};
        GetWindowTextW(button, label, static_cast<int>(std::size(label)));
        DrawTextW(dc, label, -1, &r, DT_SINGLELINE | DT_VCENTER | (is_toggle ? DT_LEFT : DT_CENTER) |
                  ((SendMessageW(button, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0));
    });
}

LRESULT CALLBACK paint_progress(HWND bar, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    constexpr UINT_PTR animation = 1;
    if (message == WM_NCDESTROY) RemoveWindowSubclass(bar, paint_progress, id);
    if (message == WM_ERASEBKGND) return TRUE;
    if (message == WM_SHOWWINDOW && !wp) KillTimer(bar, animation);
    if (message == PBM_SETMARQUEE) {
        if (wp) SetTimer(bar, animation, 16, nullptr);
        else KillTimer(bar, animation);
        InvalidateRect(bar, nullptr, FALSE);
        return TRUE;
    }
    if (message == WM_TIMER && wp == animation) {
        InvalidateRect(bar, nullptr, FALSE);
        return 0;
    }
    if (message != WM_PAINT && message != WM_PRINTCLIENT) return DefSubclassProc(bar, message, wp, lp);

    return paint_over_panel(bar, message, wp, [&](HDC dc, RECT r) {
        Gdiplus::Graphics graphics(dc);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
        const float width = static_cast<float>(r.right);
        const float height = static_cast<float>(scaled(bar, 5));
        const auto draw = [&](float left, float length, BYTE alpha) {
            if (length <= 0.f) return;
            Gdiplus::GraphicsPath path;
            round_path(path, {left, (r.bottom - height) * .5f, length, height}, height * .5f);
            const Gdiplus::SolidBrush brush(Gdiplus::Color(alpha, 255, 255, 255));
            graphics.FillPath(&brush, &path);
        };
        // Match the playback timeline on the glass panel.
        draw(0.f, width, 77);
        if (GetWindowLongPtrW(bar, GWL_STYLE) & PBS_MARQUEE) {
            const float phase = static_cast<float>(GetTickCount64() % 1600) / 1600.f;
            const float position = .5f - .5f * std::cos(phase * 6.2831853f);
            draw(position * width * .7f, width * .3f, 255);
        } else {
            const auto percent = SendMessageW(bar, PBM_GETPOS, 0, 0);
            draw(0.f, width * static_cast<float>(percent) / 100.f, 255);
        }
    });
}

LRESULT CALLBACK paint_label(HWND label, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR is_title) {
    if (message == WM_NCDESTROY) RemoveWindowSubclass(label, paint_label, id);
    if (message == WM_ERASEBKGND) return TRUE;
    if (message != WM_PAINT && message != WM_PRINTCLIENT)
        return forward_and_repaint(label, message, wp, lp);
    return paint_over_panel(label, message, wp, [&](HDC dc, RECT r) {
        if (is_title && panel.title_font) SelectObject(dc, panel.title_font);
        const bool update = GetDlgCtrlID(label) == IDC_UPDATE_STATUS;
        if (GetDlgCtrlID(label) == IDC_URL_ERROR || (update && GetWindowLongPtrW(label, GWLP_USERDATA)))
            SetTextColor(dc, RGB(255, 166, 186));
        wchar_t value[256]{};
        GetWindowTextW(label, value, static_cast<int>(std::size(value)));
        if (update) {
            RECT measured = r;
            DrawTextW(dc, value, -1, &measured, DT_WORDBREAK | DT_NOPREFIX | DT_CALCRECT);
            r.top = std::max(0L, (r.bottom - measured.bottom) / 2);
            DrawTextW(dc, value, -1, &r, DT_WORDBREAK | DT_NOPREFIX | DT_END_ELLIPSIS);
            return;
        }
        const auto type = GetWindowLongPtrW(label, GWL_STYLE) & SS_TYPEMASK;
        DrawTextW(dc, value, -1, &r, DT_WORDBREAK | (type == SS_RIGHT ? DT_RIGHT : DT_LEFT));
    });
}

// The closed face of a drop-down list. Windows still draws the open list.
LRESULT CALLBACK paint_combo(HWND combo, UINT message, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR) {
    if (message == WM_NCDESTROY) RemoveWindowSubclass(combo, paint_combo, id);
    if (message == WM_ERASEBKGND) return TRUE;
    if (message != WM_PAINT && message != WM_PRINTCLIENT)
        return forward_and_repaint(combo, message, wp, lp);
    return paint_over_panel(combo, message, wp, [&](HDC dc, RECT r) {
        const bool open = SendMessageW(combo, CB_GETDROPPEDSTATE, 0, 0) != 0;
        draw_face(dc, r, static_cast<float>(scaled(combo, 12)), Fill::Field, open, GetFocus() == combo);
        const float x = static_cast<float>(r.right - scaled(combo, 14));
        const float y = r.bottom * .5f;
        const float half = scaled(combo, 8) * .5f;
        {
            Gdiplus::Graphics graphics(dc);
            graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            const Gdiplus::SolidBrush brush(solid(control_highlight));
            const Gdiplus::PointF arrow[] = {{x - half, y - half * .7f}, {x + half, y - half * .7f}, {x, y + half * .8f}};
            graphics.FillPolygon(&brush, arrow, 3);
        }
        const auto selected = SendMessageW(combo, CB_GETCURSEL, 0, 0);
        wchar_t value[256]{};
        if (selected != CB_ERR &&
            SendMessageW(combo, CB_GETLBTEXTLEN, selected, 0) < static_cast<LRESULT>(std::size(value)))
            SendMessageW(combo, CB_GETLBTEXT, selected, reinterpret_cast<LPARAM>(value));
        r.left += scaled(combo, 10);
        r.right -= scaled(combo, 24);
        DrawTextW(dc, value, -1, &r, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_END_ELLIPSIS | DT_NOPREFIX);
    });
}

// Repaints everything that shows the panel. Fields are opaque and stay as they
// are, so typing and the caret are not disturbed while a video plays.
void invalidate_panel(HWND dialog) {
    InvalidateRect(dialog, nullptr, FALSE);
    for (HWND child = GetWindow(dialog, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        wchar_t name[32]{};
        GetClassNameW(child, name, 32);
        if (lstrcmpiW(name, L"Edit") != 0) InvalidateRect(child, nullptr, FALSE);
    }
}

void refresh_panel() {
    RECT client{};
    if (!panel.window || !GetClientRect(panel.window, &client) ||
        !ensure_panel_bitmap({client.right, client.bottom})) return;
    GdiFlush();
    if (!dialog_overlay || !dialog_overlay->copy_dialog_backdrop(panel.size, panel.pixels)) {
        const HBRUSH plain = CreateSolidBrush(surface);
        FillRect(panel.dc, &client, plain);
        DeleteObject(plain);
    }
    for (int i = 0; i < panel.edit_count; ++i) {
        draw_face(panel.dc, panel.edit_frames[i], static_cast<float>(scaled(panel.window, 12)), Fill::Field,
                  false, GetFocus() == panel.edits[i]);
    }
    invalidate_panel(panel.window);
}

void position_player_dialog(HWND dialog, const RECT* anchor) {
    const HWND owner = GetWindow(dialog, GW_OWNER);
    RECT bounds{}, modal{};
    if (!owner || !GetWindowRect(owner, &bounds) || !GetWindowRect(dialog, &modal)) return;
    const RECT original_owner = bounds;
    const LONG width = modal.right - modal.left;
    const LONG height = modal.bottom - modal.top;
    const LONG padding = MulDiv(8, GetDpiForWindow(dialog), 96);

    MONITORINFO monitor{sizeof(monitor)};
    if (GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &monitor)) {
        const RECT& work = monitor.rcWork;
        RECT visible{};
        if (!IntersectRect(&visible, &bounds, &work)) visible = bounds;
        if (!IsZoomed(owner) && (visible.right - visible.left < width ||
                                visible.bottom - visible.top < height) &&
            width <= work.right - work.left && height <= work.bottom - work.top) {
            // Fixed-size dialogs need room for every input. Grow a small player
            // window just enough to keep the entire dialog reachable.
            const LONG w = std::min(work.right - work.left,
                                   std::max(bounds.right - bounds.left, width + 2 * padding));
            const LONG h = std::min(work.bottom - work.top,
                                   std::max(bounds.bottom - bounds.top, height + 2 * padding));
            const auto x = std::clamp(bounds.left, work.left, work.right - w);
            const auto y = std::clamp(bounds.top, work.top, work.bottom - h);
            SetWindowPos(owner, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            GetWindowRect(owner, &bounds);
        }
        if (IntersectRect(&visible, &bounds, &work) &&
            visible.right - visible.left >= width && visible.bottom - visible.top >= height)
            bounds = visible;
    }

    LONG x = bounds.left + (bounds.right - bounds.left - width) / 2;
    LONG y = bounds.top + (bounds.bottom - bounds.top - height) / 2;
    if (anchor && anchor->right > anchor->left) {
        RECT button = *anchor;
        RECT owner_now{};
        if (GetWindowRect(owner, &owner_now))
            OffsetRect(&button, owner_now.left - original_owner.left, owner_now.top - original_owner.top);
        const LONG right = std::max(bounds.left, bounds.right - width);
        const LONG bottom = std::max(bounds.top, bounds.bottom - height);
        x = std::clamp(button.right - width, bounds.left, right);
        const LONG below = button.bottom + padding / 2;
        const LONG above = button.top - height - padding / 2;
        y = below > bottom && above >= bounds.top ? above : std::clamp(below, bounds.top, bottom);
    }
    SetWindowPos(dialog, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void strip_system_frame(HWND window, LONG_PTR styles, LONG_PTR extended_styles) {
    const auto style = GetWindowLongPtrW(window, GWL_STYLE);
    const auto ex_style = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (!(style & styles) && !(ex_style & extended_styles)) return;
    SetWindowLongPtrW(window, GWL_STYLE, style & ~styles);
    SetWindowLongPtrW(window, GWL_EXSTYLE, ex_style & ~extended_styles);
    SetWindowPos(window, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
}

// The edit control is a plain rectangle, so it moves inside its rounded frame.
void place_edit(HWND edit) {
    if (panel.edit_count == static_cast<int>(std::size(panel.edits))) return;
    const HWND dialog = GetParent(edit);
    RECT frame{};
    GetWindowRect(edit, &frame);
    MapWindowPoints(HWND_DESKTOP, dialog, reinterpret_cast<POINT*>(&frame), 2);
    panel.edits[panel.edit_count] = edit;
    panel.edit_frames[panel.edit_count++] = frame;

    TEXTMETRICW metrics{};
    HDC dc = GetDC(edit);
    const auto font = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(edit, WM_GETFONT, 0, 0)));
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, font);
    ReleaseDC(edit, dc);
    const int inset = scaled(edit, 9);
    const LONG height = std::min(metrics.tmHeight, frame.bottom - frame.top - 4);
    SendMessageW(edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    SetWindowPos(edit, nullptr, frame.left + inset, (frame.top + frame.bottom - height) / 2,
                 frame.right - frame.left - 2 * inset, height, SWP_NOZORDER | SWP_NOACTIVATE);
}

BOOL CALLBACK theme_control(HWND control, LPARAM) {
    wchar_t name[32]{};
    GetClassNameW(control, name, 32);
    if (GetDlgCtrlID(control) == IDC_UPDATE_PROGRESS) {
        SetWindowTheme(control, L"", L"");
        strip_system_frame(control, WS_BORDER, WS_EX_CLIENTEDGE | WS_EX_STATICEDGE);
        SetWindowSubclass(control, paint_progress, 1, 0);
    } else if (lstrcmpiW(name, L"Button") == 0) {
        const auto type = GetWindowLongPtrW(control, GWL_STYLE) & BS_TYPEMASK;
        SetWindowSubclass(control, paint_button, 1, type == BS_AUTOCHECKBOX);
    } else if (lstrcmpiW(name, L"Static") == 0) {
        wchar_t caption[128]{}, value[128]{};
        GetWindowTextW(GetParent(control), caption, 128);
        GetWindowTextW(control, value, 128);
        SetWindowSubclass(control, paint_label, 1, value[0] && lstrcmpW(caption, value) == 0);
    } else if (lstrcmpiW(name, L"ComboBox") == 0) {
        SetWindowTheme(control, L"DarkMode_CFD", nullptr);
        SetWindowSubclass(control, paint_combo, 1, 0);
    } else if (lstrcmpiW(name, L"Edit") == 0) {
        SetWindowTheme(control, L"", L"");
        strip_system_frame(control, WS_BORDER,
                           WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE);
        place_edit(control);
    }
    return TRUE;
}

void open_panel(HWND dialog) {
    panel = {};
    panel.window = dialog;
    LOGFONTW font{};
    if (GetObjectW(reinterpret_cast<HFONT>(SendMessageW(dialog, WM_GETFONT, 0, 0)), sizeof(font), &font)) {
        font.lfWeight = FW_SEMIBOLD;
        panel.title_font = CreateFontIndirectW(&font);
    }
    SetWindowLongPtrW(dialog, GWL_STYLE, GetWindowLongPtrW(dialog, GWL_STYLE) | WS_CLIPCHILDREN);
    EnumChildWindows(dialog, theme_control, 0);
    if (dialog_overlay) dialog_overlay->set_dialog(dialog, GetDlgItem(dialog, IDC_URL_INPUT) ? url : settings);
    refresh_panel();
}

void close_panel() {
    if (dialog_overlay) dialog_overlay->set_dialog(nullptr, settings);
    release_panel_bitmap();
    if (panel.title_font) DeleteObject(panel.title_font);
    panel = {};
}
}

DialogGlass::DialogGlass(OverlayWindow& overlay) {
    // GDI+ smooths the control outlines. It stays loaded once a dialog was opened.
    static const auto gdiplus = [] {
        ULONG_PTR token = 0;
        const Gdiplus::GdiplusStartupInput input;
        Gdiplus::GdiplusStartup(&token, &input, nullptr);
        return token;
    }();
    static_cast<void>(gdiplus);
    dialog_overlay = &overlay;
    overlay.on_dialog_backdrop = refresh_panel;
}

DialogGlass::~DialogGlass() {
    if (dialog_overlay) dialog_overlay->on_dialog_backdrop = nullptr;
    dialog_overlay = nullptr;
}

INT_PTR style_player_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp, const RECT* anchor) {
    switch (message) {
        case WM_INITDIALOG: {
            // The template describes the client area. Without its frame the
            // window has to shrink to that size.
            RECT client{};
            GetClientRect(dialog, &client);
            strip_system_frame(dialog, WS_CAPTION | WS_THICKFRAME,
                               WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE);
            const DWMNCRENDERINGPOLICY rendering = DWMNCRP_DISABLED;
            DwmSetWindowAttribute(dialog, DWMWA_NCRENDERING_POLICY, &rendering, sizeof(rendering));
            SetWindowPos(dialog, nullptr, 0, 0, client.right, client.bottom,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            position_player_dialog(dialog, anchor);
            open_panel(dialog);
            break;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDC_PLAYER_DIALOG_CLOSE) {
                EndDialog(dialog, IDCANCEL);
                return TRUE;
            }
            if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) refresh_panel();
            break;
        case WM_LBUTTONDOWN: {
            RECT header{0, 0, 0, 28};
            MapDialogRect(dialog, &header);
            if (GET_Y_LPARAM(lp) >= 0 && GET_Y_LPARAM(lp) < header.bottom) {
                POINT cursor{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
                ClientToScreen(dialog, &cursor);
                SendMessageW(dialog, WM_NCLBUTTONDOWN, HTCAPTION, MAKELPARAM(cursor.x, cursor.y));
                return TRUE;
            }
            break;
        }
        case WM_MOVE:
            // The overlay redraws the shadow, then hands over the new backdrop.
            if (panel.window == dialog && dialog_overlay) dialog_overlay->render();
            break;
        case WM_DESTROY:
            if (panel.window == dialog) close_panel();
            break;
        case WM_ERASEBKGND:
            if (panel.window == dialog && panel.dc) {
                BitBlt(reinterpret_cast<HDC>(wp), 0, 0, panel.size.cx, panel.size.cy, panel.dc, 0, 0, SRCCOPY);
            }
            return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            const HDC dc = BeginPaint(dialog, &ps);
            if (panel.window == dialog && panel.dc)
                BitBlt(dc, 0, 0, panel.size.cx, panel.size.cy, panel.dc, 0, 0, SRCCOPY);
            EndPaint(dialog, &ps);
            return TRUE;
        }
        // Only edit fields and open lists still draw their own background.
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            const auto dc = reinterpret_cast<HDC>(wp);
            SetTextColor(dc, text);
            SetBkColor(dc, control_fill);
            return reinterpret_cast<INT_PTR>(control_brush());
        }
    }
    return FALSE;
}
