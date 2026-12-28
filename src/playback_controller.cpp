#include "playback_controller.hpp"
#include "playback_options.hpp"
#include "playback_format.hpp"

void PlaybackController::open_url(const std::wstring& url) {
    if (queue_.apply(queue_.open_url(url)) == PlaylistChange::OpenCurrent) {
        load_current_();
        mpv_.set_pause(false);
    }
}

void PlaybackController::open_stream(const MediaOpenRequest& request) {
    queue_.clear();
    mpv_.load_stream(request);
    mpv_.set_pause(false);
}

void PlaybackController::dispatch(SmtcAction action) {
    switch (action) {
        case SmtcAction::Play:
            mpv_.set_pause(false);
            break;
        case SmtcAction::Pause:
        case SmtcAction::Stop:
            mpv_.set_pause(true);
            break;
        case SmtcAction::Next:
            if (queue_.next()) load_current_();
            break;
        case SmtcAction::Previous:
            if (queue_.previous()) load_current_();
            break;
    }
}

void PlaybackController::end_of_file() {
    if (settings_.auto_next && queue_.next()) {
        load_current_();
        mpv_.set_pause(false);
    }
}

void PlaybackController::scrub(double fraction, ScrubPhase phase) {
    if (scrub_throttle_.should_seek(phase)) {
        mpv_.seek_fraction(fraction, phase == ScrubPhase::Commit);
    }
}

void PlaybackController::set_volume(double volume) {
    if (mpv_.state().muted && volume > 0.5) mpv_.toggle_mute();
    mpv_.set_volume(volume);
    settings_.volume = clamp_volume(volume);
}

void PlaybackController::set_speed(double speed) {
    mpv_.set_speed(speed);
    settings_.speed = clamp_playback_speed(speed);
}
