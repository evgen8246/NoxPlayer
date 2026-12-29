#include <utility>

#include "playback_controller.hpp"
#include "playback_options.hpp"
#include "playback_events.hpp"
#include "playback_format.hpp"

void PlaybackController::engine_ready() {
    ready_ = true;
    // Import may have completed before libmpv finished starting.
    load_current();
}

void PlaybackController::shutdown() {
    if (!ready_) return;
    persist_position();
    ready_ = false;
}

void PlaybackController::persist_position() {
    const auto& state = mpv_.state();
    if (!current_local_.empty() && state.has_media) {
        if (completed_position(state.time_pos, state.duration)) {
            if (!history_.remember(current_local_, state.duration, state.duration) && on_history_error) on_history_error();
            mpv_.delete_watch_later(current_local_);
        } else if (state.time_pos > 0.0 && state.duration > 0.0) {
            if (!history_.remember(current_local_, state.time_pos, state.duration) && on_history_error) on_history_error();
            mpv_.write_watch_later();
        }
    }
    current_local_.clear();
}

void PlaybackController::load_current() {
    const auto* item = queue_.model().current();
    if (!item) return;
    if (ready_) {
        persist_position();
        on_prepare(item->path);
        if (!item->remote) current_local_ = item->path;
        mpv_.load_file(*item);
    }
    on_title(item->title);
}

void PlaybackController::select(size_t index) {
    if (queue_.select(index)) load_current();
}

PlaylistChange PlaybackController::apply_import(PlaylistBatch batch) {
    const auto change = queue_.apply(std::move(batch));
    if (change == PlaylistChange::OpenCurrent) load_current();
    return change;
}

void PlaybackController::open_url(const std::wstring& url) {
    if (apply_import(queue_.open_url(url)) == PlaylistChange::OpenCurrent) {
        mpv_.set_pause(false);
    }
}

void PlaybackController::open_stream(const MediaOpenRequest& request) {
    persist_position();
    on_prepare(request.url);
    queue_.clear();
    mpv_.load_stream(request);
    mpv_.set_pause(false);
    on_title(mpv_.state().media_title);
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
            if (queue_.next()) load_current();
            break;
        case SmtcAction::Previous:
            if (queue_.previous()) load_current();
            break;
    }
}

void PlaybackController::end_of_file() {
    if (!current_local_.empty()) {
        const double duration = mpv_.state().duration;
        if (duration > 0.0 && !history_.remember(current_local_, duration, duration) && on_history_error) on_history_error();
        mpv_.delete_watch_later(current_local_);
    }
    if (settings_.auto_next && queue_.next()) {
        load_current();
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

double PlaybackController::adjust_volume(double delta) {
    // The wheel changes the saved level without undoing mute.
    const double target = clamp_volume(settings_.volume + delta);
    mpv_.set_volume(target);
    settings_.volume = target;
    return target;
}

void PlaybackController::set_speed(double speed) {
    mpv_.set_speed(speed);
    settings_.speed = clamp_playback_speed(speed);
}
