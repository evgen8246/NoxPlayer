#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

struct mpv_handle;
struct mpv_event_log_message;
struct mpv_event_property;
struct MediaOpenRequest;
struct PlaylistItem;

#include "playback_state.hpp"

class MpvEngine {
public:
    MpvEngine() = default;
    ~MpvEngine();

    MpvEngine(const MpvEngine&) = delete;
    MpvEngine& operator=(const MpvEngine&) = delete;

    bool init(HWND video_hwnd, std::function<bool()> on_wakeup);
    void shutdown();
    void process_events();

    void load_file(const PlaylistItem& item, bool disk_cache = false);
    void load_stream(const MediaOpenRequest& req);
    void toggle_pause();
    void set_pause(bool paused);
    void seek_relative(double delta_sec);
    void seek_absolute(double sec, bool exact = false);
    void seek_fraction(double frac, bool exact = false);
    void step_chapter(int delta);
    void set_volume(double vol);
    void adjust_volume(double delta);
    void toggle_mute();
    void set_speed(double speed);
    void set_ram_cache_mb(int total_mb);
    void set_zoom(double zoom);
    void adjust_zoom(double delta);
    void select_audio_track(int64_t id);
    void select_sub_track(int64_t id); // 0 = Выкл.
    void add_external_sub(std::wstring_view path);
    void write_watch_later();

    const PlaybackState& state() const { return state_; }

    std::function<void()> on_state_changed;
    std::function<void(bool network)> on_playback_error;
    std::function<void()> on_eof_reached;

private:
    static void wakeup_trampoline(void* ctx);
    void request_wakeup();

    void init_log_file();
    void close_log_file();
    void handle_log_message(const mpv_event_log_message* msg);
    bool apply_property(uint64_t id, const mpv_event_property* event);
    void clear_media_state();
    void log_disk_cache();
    void refresh_tracks();
    void refresh_chapters();

    mpv_handle* mpv_ = nullptr;
    std::function<bool()> on_wakeup_;
    std::atomic_bool wakeup_queued_{false};
    PlaybackState state_{};
    bool remote_media_ = false;
    bool log_disk_cache_pending_ = false;
    bool eof_notified_ = false;
    bool eof_pending_callback_ = false;

    std::ofstream log_stream_;
};
