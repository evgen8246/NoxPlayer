#pragma once

#include <functional>
#include <utility>

#include "mpv_engine.hpp"
#include "playback_queue.hpp"
#include "player_settings.hpp"
#include "scrub_throttle.hpp"
#include "smtc_controller.hpp"

class PlaybackController {
public:
    PlaybackController(MpvEngine& engine, PlaybackQueue& queue, PlayerSettings& settings,
                       std::function<void()> load_current)
        : mpv_(engine), queue_(queue), settings_(settings), load_current_(std::move(load_current)) {}

    void open_url(const std::wstring& url);
    void open_stream(const MediaOpenRequest& request);
    void dispatch(SmtcAction action);
    void end_of_file();
    void scrub(double fraction, ScrubPhase phase);
    void set_volume(double volume);
    void set_speed(double speed);
    void toggle_pause() { mpv_.toggle_pause(); }
    void toggle_mute() { mpv_.toggle_mute(); }

private:
    MpvEngine& mpv_;
    PlaybackQueue& queue_;
    PlayerSettings& settings_;
    std::function<void()> load_current_;
    ScrubThrottle scrub_throttle_;
};
