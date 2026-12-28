#pragma once

#include <windows.h>
#include <shellapi.h>

#include <string>
#include <string_view>
#include <vector>

#include "app_config.hpp"
#include "ipc_bridge.hpp"
#include "mpv_engine.hpp"
#include "playback_queue.hpp"
#include "overlay_window.hpp"
#include "playback_events.hpp"
#include "smtc_controller.hpp"
#include "playback_controller.hpp"
#include "single_instance.hpp"
#include "taskbar_progress.hpp"
#include "startup_clock.hpp"
#include "thumb_cache.hpp"
#include "thumb_generator.hpp"
#include "window_appearance.hpp"

class MainWindow {
public:
    static constexpr wchar_t kClassName[] = L"MiniPlayerMainWindowClass";

    explicit MainWindow(SingleInstance& instance) : instance_(instance) {}
    ~MainWindow();

    bool create(HINSTANCE hInstance);
    int run_message_loop();
    void open_files(const std::vector<std::wstring>& paths, bool append = false);
    // Inputs from a command line, this process's own or a forwarded one.
    void open_launch_inputs(const std::vector<std::wstring>& inputs);

private:
    static constexpr UINT kMsgMpvWakeup  = WM_APP + 1;
    static constexpr UINT kMsgSmtcAction = WM_APP + 2;
    static constexpr UINT kMsgSmtcSeek   = WM_APP + 3;
    static constexpr UINT kMsgThumbReady    = WM_APP + 4;
    static constexpr UINT kMsgImportReady   = WM_APP + 5;
    static constexpr UINT kMsgIpcOpenStream = WM_APP + 6;

    static constexpr UINT kMsgEngineReady   = WM_APP + 7;
    static constexpr UINT kMsgGraphicsReady = WM_APP + 8;
    static constexpr UINT kMsgSystemMedia   = WM_APP + 9;

    static constexpr UINT_PTR kTimerHideHud      = 10;
    static constexpr UINT     kHudHideMs         = 2000;
    static constexpr UINT_PTR kTimerAutoPipCheck = 11;
    static constexpr UINT     kAutoPipCheckMs    = 400;

    enum MenuCmd : UINT {
        kCmdOpenFile      = 1001,
        kCmdAppendFiles   = 1002,
        kCmdTogglePlaylist= 1003,
        kCmdOpenUrl       = 1004,
        kCmdSettings      = 1005,
        kCmdAlwaysOnTop   = 1006,
        kCmdPictureInPicture = 1007,
        kCmdZoomBase      = 1200, // 1200..1205
        kCmdOpenMpvLog    = 1401,
        kCmdExit          = 1999,
    };

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
    LRESULT handle_message(UINT msg, WPARAM wp, LPARAM lp);

    void finish_engine_startup();
    void apply_playback_settings();
    bool handle_key_down(WPARAM key, LPARAM flags);
    void open_pending_streams();
    void shutdown();
    void prepare_media(std::wstring_view path);
    void persist_current_media();
    void update_media_title(const std::wstring& title);

    template<class ShowDialog>
    auto run_modal(ShowDialog show) {
        const bool previous = modal_dialog_open_;
        modal_dialog_open_ = true;
        KillTimer(hwnd_, kTimerHideHud);
        ensure_cursor_visible();
        const auto result = show();
        modal_dialog_open_ = previous;
        if (hwnd_ && !previous) show_hud_temporarily();
        return result;
    }

    template<class ShowDialog>
    auto run_player_dialog(ShowDialog show) {
        return run_modal([&] {
            const HWND panel = overlay_.hwnd();
            const bool was_enabled = panel && IsWindowEnabled(panel);
            if (was_enabled) EnableWindow(panel, FALSE);
            RECT compact{};
            const bool restore_compact = picture_in_picture_ && GetWindowRect(hwnd_, &compact);
            const auto result = [&] {
                const DialogGlass glass(overlay_);
                return show();
            }();
            if (restore_compact && picture_in_picture_) {
                SetWindowPos(hwnd_, nullptr, compact.left, compact.top,
                             compact.right - compact.left, compact.bottom - compact.top,
                             SWP_NOZORDER | SWP_NOACTIVATE);
            }
            if (was_enabled && panel == overlay_.hwnd()) EnableWindow(panel, TRUE);
            return result;
        });
    }

    void wire_callbacks();
    void sync_overlay_state();
    void load_current_playlist_item();
    void apply_import(PlaylistBatch batch);

    void show_hud_temporarily();
    void note_pointer_movement();
    void hide_hud_and_cursor();
    void ensure_cursor_visible();
    void toggle_fullscreen();
    void set_picture_in_picture(bool enabled, bool show_osd = true);
    void set_always_on_top(bool enabled, bool show_osd = true);
    void toggle_always_on_top();
    void update_auto_pip_on_activate(bool active, HWND other_hwnd);
    void set_auto_pip_timer(bool enabled);
    bool can_enter_auto_pip() const;
    bool enter_auto_pip();
    void minimize_from_pip();
    void clear_pip_state();
    void exit_pip(bool restore_fullscreen);
    void check_pip_window();
    void apply_window_topmost(bool force = false);
    void handle_mouse_wheel(WPARAM wp);
    void restore_window_position();
    void handle_drop(HDROP drop);
    void show_context_menu(POINT screen_pt);
    void run_menu_command(UINT cmd);
    void open_file_dialog(bool append_to_playlist);
    void open_subtitle_dialog();
    void open_url_dialog(bool home_button = false);
    void open_settings_dialog();
    void open_mpv_log();
    void capture_normal_window_rect();

    HWND hwnd_ = nullptr;
    AppConfig config_{};
    std::wstring current_local_;
    MpvEngine mpv_{};
    PlaybackQueue queue_;
    RecentVideos recent_;
    OverlayWindow overlay_{mpv_.state(), queue_.model(), recent_};
    ThumbGenerator thumb_gen_{};
    SmtcController smtc_{};
    TaskbarProgress taskbar_{};
    PlaybackController playback_{mpv_, queue_, config_, [this] { load_current_playlist_item(); }};
    SingleInstance& instance_;
    IpcBridge ipc_bridge_{};

    StartupTimings startup_;
    bool initialized_ = false;
    bool startup_failed_ = false;
    bool modal_dialog_open_ = false;
    BufferingNotice buffering_notice_;

    bool fullscreen_ = false;
    bool picture_in_picture_ = false;
    bool auto_pip_active_ = false;
    bool auto_pip_restore_fullscreen_ = false;
    bool pip_transition_ = false;
    bool in_size_move_ = false;
    bool window_topmost_ = false;
    bool auto_pip_timer_armed_ = false;
    WINDOWPLACEMENT pip_restore_{sizeof(WINDOWPLACEMENT)};
    bool fs_restore_maximized_ = false;
    WINDOWPLACEMENT prev_placement_{sizeof(WINDOWPLACEMENT)};
    POINT last_mouse_pos_{-1, -1};
    bool cursor_hidden_ = false;
};
