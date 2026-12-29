#pragma once

#include <functional>
#include <string_view>

#include "mpv_engine.hpp"
#include "playback_queue.hpp"
#include "player_settings.hpp"
#include "recent.hpp"
#include "scrub_throttle.hpp"
#include "smtc_controller.hpp"

class PlaybackController {
public:
    PlaybackController(MpvEngine& engine, PlaybackQueue& queue, PlayerSettings& settings, RecentVideos& history)
        : mpv_(engine), queue_(queue), settings_(settings), history_(history) {}

    std::function<void(std::wstring_view)> on_prepare;
    std::function<void(const std::wstring&)> on_title;

    std::function<void()> on_history_error;

    bool ready() const { return ready_; }
    void engine_ready();
    void shutdown();
    void select(size_t index);
    PlaylistChange apply_import(PlaylistBatch batch);
    void open_url(const std::wstring& url);
    void open_stream(const MediaOpenRequest& request);
    void dispatch(SmtcAction action);
    void end_of_file();
    void scrub(double fraction, ScrubPhase phase);
    void set_volume(double volume);
    double adjust_volume(double delta);
    void set_speed(double speed);
    void toggle_pause() { mpv_.toggle_pause(); }
    void toggle_mute() { mpv_.toggle_mute(); }

private:
    MpvEngine& mpv_;
    PlaybackQueue& queue_;
    PlayerSettings& settings_;
    RecentVideos& history_;
    ScrubThrottle scrub_throttle_;
    bool ready_ = false;
    std::wstring current_local_;

    void load_current();
    void persist_position();
};
