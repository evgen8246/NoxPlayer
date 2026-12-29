#pragma once

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <fstream>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

struct mpv_handle;
struct mpv_event_log_message;
struct mpv_event_property;
struct mpv_node;
struct PlaylistItem;
struct StartupTimings;

#include "media_request.hpp"
#include "hls_loader.hpp"
#include "playback_state.hpp"
#include "playback_events.hpp"

class MpvEngine {
public:
    MpvEngine() = default;
    ~MpvEngine();

    MpvEngine(const MpvEngine&) = delete;
    MpvEngine& operator=(const MpvEngine&) = delete;

    void begin_init(HWND video_hwnd, UINT ready_message);
    bool finish_init(std::function<bool()> on_wakeup);
    void shutdown();
    void process_events();
    void log_startup(const StartupTimings& times);

    void load_file(const PlaylistItem& item);
    void load_stream(const MediaOpenRequest& req);
    bool cancel_stream(uint64_t id);
    void select_quality(size_t index);  // Into state().qualities.
    void toggle_pause();
    void set_pause(bool paused);
    void seek_relative(double delta_sec);
    void seek_absolute(double sec, bool exact = false);
    void seek_fraction(double frac, bool exact = false);
    void step_chapter(int delta);
    void set_volume(double vol);
    void toggle_mute();
    void set_speed(double speed);
    void apply_global_audio_settings(double volume, double speed);
    void set_ram_cache_mb(int total_mb);
    bool set_upscaler_preset(int preset);
    void set_zoom(double zoom);
    void adjust_zoom(double delta);
    void select_audio_track(int64_t id);
    void select_sub_track(int64_t id); // 0 = Выкл.
    void add_external_sub(std::wstring_view path);
    void write_watch_later();
    void delete_watch_later(const std::wstring& path);

    const PlaybackState& state() const { return state_; }

    std::function<void()> on_first_playback;
    std::function<void()> on_state_changed;
    std::function<void()> on_file_loaded;
    std::function<void(bool network)> on_playback_error;
    std::function<void()> on_quality_switch_failed;
    std::function<void(uint64_t id, bool playing)> on_stream_confirmation;
    std::function<void()> on_eof_reached;

private:
    mpv_handle* prepare(HWND video_hwnd);
    void observe_properties();
    static void wakeup_trampoline(void* ctx);
    void request_wakeup();

    int submit_command(const char** command, uint64_t* request_id = nullptr);
    void finish_stream_confirmation(bool playing);
    void submit_property(const char* name, int format, void* value);
    void log_async_error(uint64_t id, const char* operation, const char* stage, int error);

    void init_log_file();
    void close_log_file();
    void handle_log_message(const mpv_event_log_message* msg);
    bool apply_property(uint64_t id, const mpv_event_property* event);
    void clear_media_state();
    void log_disk_cache();
    void refresh_tracks();
    void refresh_chapters();
    bool update_cache_ranges(const mpv_node* cache);
    void start_stream(double position, int64_t hls_bitrate);
    bool restore_quality();
    void load_hls_variants(const MediaOpenRequest& request);

    std::thread initializer_;
    mpv_handle* prepared_ = nullptr;
    mpv_handle* mpv_ = nullptr;
    std::function<bool()> on_wakeup_;
    std::atomic_bool wakeup_queued_{false};
    PlaybackState state_{};
    int64_t library_ms_ = 0;
    int64_t engine_ms_ = 0;
    bool first_playback_ = true;
    bool check_local_resume_ = false;
    std::wstring local_path_;
    bool remote_media_ = false;
    bool observing_stream_cache_ = false;
    bool log_disk_cache_pending_ = false;
    EndOfFile eof_;
    HlsLoader hls_loader_;
    std::vector<VideoTrack> hls_tracks_;
    MediaOpenRequest stream_;  // Last browser stream; empty URL for files.

    struct PreviousQuality {
        std::wstring url;
        double position;
        int64_t bitrate;
    };
    std::optional<PreviousQuality> previous_quality_;
    int64_t stream_bitrate_ = 0;

    uint64_t stream_confirmation_id_ = 0;
    uint64_t stream_owner_id_ = 0;
    uint64_t stream_load_command_ = 0;
    int64_t stream_entry_id_ = 0;
    int64_t current_entry_id_ = 0;
    uint64_t next_request_id_ = 0;
    // Command and property names are string literals at the call sites.
    std::unordered_map<uint64_t, const char*> pending_requests_;
    std::ofstream log_stream_;
};
