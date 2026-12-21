#pragma once

#include <windows.h>

#include <string>
#include <vector>

#include "app_config.hpp"
#include "mpv_engine.hpp"
#include "media_import.hpp"
#include "overlay_window.hpp"
#include "playlist_model.hpp"
#include "smtc_controller.hpp"
#include "scrub_throttle.hpp"
#include "taskbar_progress.hpp"
#include "thumb_cache.hpp"
#include "thumb_generator.hpp"

class MainWindow {
public:
    MainWindow() = default;
    ~MainWindow();

    bool create(HINSTANCE hInstance, int nCmdShow);
    int run_message_loop();
    void open_files(const std::vector<std::wstring>& paths, bool append = false);

private:
    static constexpr UINT kMsgMpvWakeup  = WM_APP + 1;
    static constexpr UINT kMsgSmtcAction = WM_APP + 2;
    static constexpr UINT kMsgSmtcSeek   = WM_APP + 3;
    static constexpr UINT kMsgThumbReady = WM_APP + 4;
    static constexpr UINT kMsgImportReady = WM_APP + 5;

    static constexpr UINT_PTR kTimerHideHud = 10;
    static constexpr UINT     kHudHideMs    = 2000;

    enum MenuCmd : UINT {
        kCmdOpenFile      = 1001,
        kCmdAppendFiles   = 1002,
        kCmdTogglePlaylist= 1003,
        kCmdOpenUrl       = 1004,
        kCmdZoomBase      = 1200, // 1200..1205
        kCmdOpenMpvLog    = 1401,
        kCmdExit          = 1999,
    };

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle_message(UINT msg, WPARAM wp, LPARAM lp);

    void wire_callbacks();
    void sync_overlay_state();
    void sync_playlist();
    void load_current_playlist_item();
    void apply_import(const media::ImportResult& result);
    void handle_smtc_action(SmtcAction action);

    void show_hud_temporarily();
    void hide_hud_and_cursor();
    void toggle_fullscreen();
    void handle_mouse_wheel(WPARAM wp);
    void show_context_menu(POINT screen_pt);
    void open_file_dialog(bool append_to_playlist);
    void open_subtitle_dialog();
    void open_url_dialog();
    void open_mpv_log();
    void capture_normal_window_rect();

    HWND hwnd_ = nullptr;
    AppConfig config_{};
    MpvEngine mpv_{};
    OverlayWindow overlay_{};
    ThumbGenerator thumb_gen_{};
    SmtcController smtc_{};
    TaskbarProgress taskbar_{};
    PlaylistModel playlist_{};
    ScrubThrottle scrub_throttle_;
    media::ImportWorker import_worker_;

    bool initialized_ = false;

    bool fullscreen_ = false;
    WINDOWPLACEMENT prev_placement_{sizeof(WINDOWPLACEMENT)};
    POINT last_mouse_pos_{-1, -1};
    bool cursor_hidden_ = false;
};
