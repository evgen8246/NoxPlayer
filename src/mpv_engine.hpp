#pragma once

#include <windows.h>

#include <cstdint>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

struct mpv_handle;
struct mpv_event_log_message;

struct TrackInfo {
    int64_t id = 0;
    std::wstring type;     // "audio" / "sub"
    std::wstring title;
    std::wstring lang;
    std::wstring channels; // "Стерео", "5.1" и т.д.
    bool selected = false;
};

struct ChapterInfo {
    double time = 0.0;
    std::wstring title;
};

struct PlaybackState {
    bool has_media = false;
    bool paused = true;
    bool muted = false;
    double time_pos = 0.0;
    double duration = 0.0;
    double volume = 100.0;
    double speed = 1.0;
    double zoom = 0.0;
    std::wstring media_title;
    std::wstring current_path;
    std::vector<TrackInfo> audio_tracks;
    std::vector<TrackInfo> sub_tracks;
    std::vector<ChapterInfo> chapters;
};

class MpvEngine {
public:
    MpvEngine() = default;
    ~MpvEngine();

    MpvEngine(const MpvEngine&) = delete;
    MpvEngine& operator=(const MpvEngine&) = delete;

    bool init(HWND video_hwnd, std::function<void()> on_wakeup);
    void shutdown();
    void process_events();

    void load_file(std::wstring_view path);
    void toggle_pause();
    void set_pause(bool paused);
    void seek_relative(double delta_sec);
    void seek_absolute(double sec);
    void seek_fraction(double frac);
    void step_chapter(int delta);
    void set_volume(double vol);
    void adjust_volume(double delta);
    void toggle_mute();
    void set_speed(double speed);
    void set_zoom(double zoom);
    void adjust_zoom(double delta);
    void select_audio_track(int64_t id);
    void select_sub_track(int64_t id); // 0 = Выкл.
    void add_external_sub(std::wstring_view path);
    void write_watch_later();

    const PlaybackState& state() const { return state_; }

    std::function<void()> on_state_changed;

private:
    static void wakeup_trampoline(void* ctx);

    void init_log_file();
    void close_log_file();
    void handle_log_message(const mpv_event_log_message* msg);
    void refresh_tracks();
    void refresh_chapters();

    mpv_handle* mpv_ = nullptr;
    std::function<void()> on_wakeup_;
    PlaybackState state_{};

    std::mutex log_mtx_;
    std::ofstream log_stream_;
    std::wstring log_path_;
};
