#include "main_window.hpp"
#include "window_appearance.hpp"

#include <algorithm>
#include <cmath>

#include "http_media_url.hpp"
#include "../resources/resource.h"

namespace {

constexpr UINT_PTR kRevealTimer = 1;
constexpr unsigned kRevealDuration = 160;

struct OpenUrlDialog {
    std::wstring url;
    bool disk_cache = false;
    RECT anchor{};
    RECT destination{};
    LONG reveal_offset = 0;
    ULONGLONG reveal_started = 0;
};

INT_PTR CALLBACK url_dialog_proc(HWND dialog, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_INITDIALOG) {
        auto* options = reinterpret_cast<OpenUrlDialog*>(lp);
        style_player_dialog(dialog, message, wp, lp, &options->anchor);
        SetWindowLongPtrW(dialog, DWLP_USER, reinterpret_cast<LONG_PTR>(options));
        SendDlgItemMessageW(dialog, IDC_URL_INPUT, EM_SETLIMITTEXT, media::max_url_length + 1, 0);
        CheckDlgButton(dialog, IDC_URL_DISK_CACHE, options->disk_cache ? BST_CHECKED : BST_UNCHECKED);

        BOOL animate = FALSE;
        if (options->anchor.right > options->anchor.left &&
            SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && animate &&
            GetWindowRect(dialog, &options->destination)) {
            const LONG distance = MulDiv(14, GetDpiForWindow(dialog), 96);
            options->reveal_offset = options->destination.bottom <= options->anchor.top
                ? distance : -distance;
            if (SetTimer(dialog, kRevealTimer, 16, nullptr)) {
                options->reveal_started = GetTickCount64();
                SetWindowPos(dialog, nullptr, options->destination.left,
                             options->destination.top + options->reveal_offset,
                             0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        SetFocus(GetDlgItem(dialog, IDC_URL_INPUT));
        return FALSE;
    }
    if (message == WM_TIMER && wp == kRevealTimer) {
        auto* options = reinterpret_cast<OpenUrlDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));
        if (!options) return FALSE;
        const auto elapsed = std::min<ULONGLONG>(GetTickCount64() - options->reveal_started, kRevealDuration);
        const auto remaining = 1.0 - static_cast<double>(elapsed) / kRevealDuration;
        const LONG offset = std::lround(options->reveal_offset * remaining * remaining * remaining);
        SetWindowPos(dialog, nullptr, options->destination.left, options->destination.top + offset,
                     0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        if (elapsed == kRevealDuration) KillTimer(dialog, kRevealTimer);
        return TRUE;
    }
    if (const auto styled = style_player_dialog(dialog, message, wp, lp)) return styled;
    if (message != WM_COMMAND) return FALSE;
    switch (LOWORD(wp)) {
        case IDOK: {
            auto* options = reinterpret_cast<OpenUrlDialog*>(GetWindowLongPtrW(dialog, DWLP_USER));
            if (!options) return FALSE;
            const HWND edit = GetDlgItem(dialog, IDC_URL_INPUT);
            const int length = GetWindowTextLengthW(edit);
            if (length <= 0 || static_cast<size_t>(length) > media::max_url_length) {
                SetDlgItemTextW(dialog, IDC_URL_ERROR, L"Введите ссылку HTTP или HTTPS.");
                SetFocus(edit);
                return TRUE;
            }
            std::wstring text(static_cast<size_t>(length) + 1, L'\0');
            text.resize(static_cast<size_t>(GetWindowTextW(edit, text.data(), length + 1)));
            const auto url = media::parse_http_media_url(text);
            if (!url) {
                SetDlgItemTextW(dialog, IDC_URL_ERROR, L"Нужна корректная ссылка HTTP или HTTPS без логина и пароля.");
                SetFocus(edit);
                SendMessageW(edit, EM_SETSEL, 0, -1);
                return TRUE;
            }

            options->url = url->url;
            const auto scheme_end = options->url.find(L':');
            options->url.replace(0, scheme_end, scheme_end == 4 ? L"http" : L"https");
            options->disk_cache = IsDlgButtonChecked(dialog, IDC_URL_DISK_CACHE) == BST_CHECKED;
            EndDialog(dialog, IDOK);
            return TRUE;
        }
        case IDCANCEL:
            EndDialog(dialog, IDCANCEL);
            return TRUE;
        default:
            return FALSE;
    }
}

}

void MainWindow::open_url_dialog(bool home_button) {
    if (modal_dialog_open_) return;
    OpenUrlDialog options{{}, config_.network_disk_cache, overlay_.url_anchor(home_button)};
    const auto result = run_player_dialog([&] {
        return DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_OPEN_URL), hwnd_,
            url_dialog_proc, reinterpret_cast<LPARAM>(&options));
    });
    if (result == -1) overlay_.show_osd(L"Не удалось открыть окно ввода URL");
    if (result != IDOK) return;

    config_.network_disk_cache = options.disk_cache;
    import_worker_.cancel();
    playlist_.set_files({options.url});
    load_current_playlist_item();
    mpv_.set_pause(false);
}
