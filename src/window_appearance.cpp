#include "window_appearance.hpp"
#include "../resources/resource.h"

#include <algorithm>
#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>
#include <uxtheme.h>

void set_window_corners(HWND window, int radius_dip) {
    RECT bounds{};
    if (!GetWindowRect(window, &bounds)) return;
    HRGN current = CreateRectRgn(0, 0, 0, 0);
    const bool clipped = current && GetWindowRgn(window, current) != ERROR;
    if (radius_dip == 0) {
        if (clipped) SetWindowRgn(window, nullptr, TRUE);
    } else {
        const UINT dpi = GetDpiForWindow(window);
        const int diameter = MulDiv(2 * radius_dip, dpi ? dpi : 96, 96);
        HRGN region = CreateRoundRectRgn(0, 0, bounds.right - bounds.left + 1,
                                        bounds.bottom - bounds.top + 1, diameter, diameter);
        if (region && ((clipped && EqualRgn(current, region)) || !SetWindowRgn(window, region, TRUE)))
            DeleteObject(region);
    }
    if (current) DeleteObject(current);
}

namespace {
constexpr int dialog_corner_radius = 14;
// Flat Win32 equivalent of the editor control tint: 18% field colour
// mixed with the #111119 surface, then composited over the dialog.
constexpr COLORREF control_tint = RGB(40, 40, 50);
constexpr COLORREF text = RGB(247, 247, 252);
constexpr COLORREF border = RGB(134, 136, 165);
constexpr COLORREF accent = RGB(177, 192, 255);

struct DialogBrushes {
    COLORREF background;
    HBRUSH background_brush = CreateSolidBrush(background);
    HBRUSH outline_brush;
    HBRUSH field_brush = CreateSolidBrush(control_tint);

    DialogBrushes(COLORREF fill, COLORREF outline)
        : background(fill), outline_brush(CreateSolidBrush(outline)) {}
    ~DialogBrushes() {
        DeleteObject(background_brush);
        DeleteObject(outline_brush);
        DeleteObject(field_brush);
    }
};

const DialogBrushes& dialog_brushes(HWND dialog) {
    // Win32 paints these child controls over the dialog’s solid tint.
    static const DialogBrushes settings(RGB(30, 31, 44), RGB(66, 68, 91));
    static const DialogBrushes url(RGB(21, 22, 33), RGB(91, 92, 100));
    return GetDlgItem(dialog, IDC_URL_INPUT) ? url : settings;
}

LRESULT CALLBACK paint_button(HWND button, UINT message, WPARAM wp, LPARAM lp,
                            UINT_PTR id, DWORD_PTR is_toggle) {
    if (message == WM_NCDESTROY) RemoveWindowSubclass(button, paint_button, id);
    if (message != WM_PAINT && message != WM_PRINTCLIENT) {
        const auto result = DefSubclassProc(button, message, wp, lp);
        switch (message) {
            case BM_SETCHECK: case BM_SETSTATE: case BM_SETSTYLE:
            case WM_SETFOCUS: case WM_KILLFOCUS: case WM_ENABLE:
            case WM_UPDATEUISTATE:
                InvalidateRect(button, nullptr, FALSE);
        }
        return result;
    }

    PAINTSTRUCT ps{};
    HDC dc = message == WM_PAINT ? BeginPaint(button, &ps) : reinterpret_cast<HDC>(wp);
    RECT r{};
    GetClientRect(button, &r);
    const auto& brushes = dialog_brushes(GetParent(button));
    FillRect(dc, &r, brushes.background_brush);
    const int saved = SaveDC(dc);
    const auto color = IsWindowEnabled(button) ? text : RGB(135, 135, 151);
    const bool primary = GetDlgCtrlID(button) == IDOK;
    const auto state = SendMessageW(button, BM_GETSTATE, 0, 0);
    const bool pressed = (state & BST_PUSHED) != 0;
    const bool checked = is_toggle && (state & BST_CHECKED);
    const int height = r.bottom - r.top;
    const auto shape_fill = checked ? accent : primary ? (pressed ? accent : text) :
                                                  (pressed ? RGB(59, 60, 83) : control_tint);
    HBRUSH fill = CreateSolidBrush(shape_fill);
    HPEN outline = CreatePen(PS_SOLID, 1, primary || checked ? shape_fill : border);
    SelectObject(dc, fill);
    SelectObject(dc, outline);
    if (is_toggle) {
        // Paint the entire interactive row in the same style as the fields.
        const auto shape_brush = SelectObject(dc, brushes.field_brush);
        const auto shape_pen = SelectObject(dc, GetStockObject(DC_PEN));
        SetDCPenColor(dc, border);
        const int corner = MulDiv(16, GetDpiForWindow(button), 96);
        RoundRect(dc, 0, 0, r.right, r.bottom, corner, corner);
        SelectObject(dc, shape_pen);
        SelectObject(dc, shape_brush);
        const UINT dpi = GetDpiForWindow(button);
        const int track_h = std::min(height - 2, MulDiv(16, dpi, 96));
        const int track_w = MulDiv(30, dpi, 96);
        const int y = (height - track_h) / 2;
        const int inset = MulDiv(3, dpi, 96);
        const int knob = track_h - 2 * inset;
        const int leading = MulDiv(8, dpi, 96);
        RoundRect(dc, leading, y, leading + track_w, y + track_h, track_h, track_h);
        const auto track_brush = SelectObject(dc, GetStockObject(DC_BRUSH));
        const auto track_pen = SelectObject(dc, GetStockObject(NULL_PEN));
        SetDCBrushColor(dc, checked ? brushes.background : color);
        const int knob_x = checked ? leading + track_w - inset - knob : leading + inset;
        Ellipse(dc, knob_x, y + inset, knob_x + knob, y + inset + knob);
        SelectObject(dc, track_pen);
        SelectObject(dc, track_brush);
        r.left += leading + track_w + MulDiv(8, dpi, 96);
    } else {
        RoundRect(dc, 0, 0, r.right, r.bottom, height, height);
    }
    SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(button, WM_GETFONT, 0, 0)));
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, primary ? brushes.background : color);
    wchar_t label[256]{};
    GetWindowTextW(button, label, static_cast<int>(sizeof label / sizeof *label));
    DrawTextW(dc, label, -1, &r, DT_SINGLELINE | DT_VCENTER |
              (is_toggle ? DT_LEFT : DT_CENTER) |
              ((SendMessageW(button, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL) ? DT_HIDEPREFIX : 0));
    if (GetFocus() == button && !(SendMessageW(button, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)) {
        InflateRect(&r, -3, -3);
        DrawFocusRect(dc, &r);
    }
    RestoreDC(dc, saved);
    DeleteObject(outline);
    DeleteObject(fill);
    if (message == WM_PAINT) EndPaint(button, &ps);
    return 0;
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

void paint_dialog_background(HWND dialog, HDC dc) {
    RECT client{};
    GetClientRect(dialog, &client);
    const auto& brushes = dialog_brushes(dialog);
    FillRect(dc, &client, brushes.background_brush);
    const UINT dpi = GetDpiForWindow(dialog);
    const int diameter = MulDiv(2 * dialog_corner_radius, dpi ? dpi : 96, 96);
    HRGN shape = CreateRoundRectRgn(0, 0, client.right + 1, client.bottom + 1, diameter, diameter);
    if (!shape) return;
    const int thickness = std::max(1, MulDiv(1, dpi ? dpi : 96, 96));
    FrameRgn(dc, shape, brushes.outline_brush, thickness, thickness);
    DeleteObject(shape);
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

BOOL CALLBACK theme_control(HWND control, LPARAM) {
    wchar_t name[32]{};
    GetClassNameW(control, name, 32);
    if (lstrcmpiW(name, L"Button") == 0) {
        const auto type = GetWindowLongPtrW(control, GWL_STYLE) & BS_TYPEMASK;
        SetWindowSubclass(control, paint_button, 1, type == BS_AUTOCHECKBOX);
    } else if (lstrcmpiW(name, L"Edit") == 0 || lstrcmpiW(name, L"ComboBox") == 0) {
        // Let the parent supply the same text and fill for edits and dropdowns.
        SetWindowTheme(control, L"", L"");
        strip_system_frame(control, WS_BORDER,
                           WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE);
        if (lstrcmpiW(name, L"Edit") == 0) {
            const auto padding = MulDiv(6, GetDpiForWindow(control), 96);
            SendMessageW(control, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN,
                         MAKELPARAM(padding, padding));
        }
    }
    return TRUE;
}
}

INT_PTR style_player_dialog(HWND dialog, UINT message, WPARAM wp, LPARAM lp, const RECT* anchor) {
    switch (message) {
        case WM_INITDIALOG: {
            strip_system_frame(dialog, WS_CAPTION | WS_THICKFRAME,
                               WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE);
            const DWMNCRENDERINGPOLICY rendering = DWMNCRP_DISABLED;
            DwmSetWindowAttribute(dialog, DWMWA_NCRENDERING_POLICY, &rendering, sizeof(rendering));
            position_player_dialog(dialog, anchor);
            set_window_corners(dialog, dialog_corner_radius);
            EnumChildWindows(dialog, theme_control, 0);
            break;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDC_PLAYER_DIALOG_CLOSE) {
                EndDialog(dialog, IDCANCEL);
                return TRUE;
            }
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
        case WM_SIZE:
            if (wp != SIZE_MINIMIZED) set_window_corners(dialog, dialog_corner_radius);
            break;
        case WM_ERASEBKGND:
            paint_dialog_background(dialog, reinterpret_cast<HDC>(wp));
            return TRUE;
        case WM_CTLCOLORDLG:
        case WM_CTLCOLORSTATIC:
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORLISTBOX: {
            const auto& brushes = dialog_brushes(dialog);
            const auto dc = reinterpret_cast<HDC>(wp);
            const auto control = reinterpret_cast<HWND>(lp);
            wchar_t name[32]{};
            GetClassNameW(control, name, 32);
            const bool input = message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX ||
                               lstrcmpiW(name, L"Edit") == 0;
            SetTextColor(dc, GetDlgCtrlID(control) == IDC_URL_ERROR
                         ? RGB(255, 166, 186) : text);
            SetBkColor(dc, input ? control_tint : brushes.background);
            return reinterpret_cast<INT_PTR>(input ? brushes.field_brush : brushes.background_brush);
        }
    }
    return FALSE;
}
