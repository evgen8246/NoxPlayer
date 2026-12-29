#include "mpv_engine.hpp"

#include <mpv/client.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <string_view>

#include "media_request.hpp"
#include "win_util.hpp"
#include "playback_options.hpp"
#include "playlist_model.hpp"
#include "startup_clock.hpp"

namespace {
enum class Property : uint64_t {
    Pause = 1, Position, Duration, Volume, Mute, Speed, Zoom, Title, Tracks,
    PausedForCache, CacheBufferingState, EofReached, StreamCache
};

struct Observation {
    Property id;
    const char* name;
    mpv_format format;
};

constexpr Observation observations[] = {
    {Property::Pause, "pause", MPV_FORMAT_FLAG},
    {Property::Position, "time-pos", MPV_FORMAT_DOUBLE},
    {Property::Duration, "duration", MPV_FORMAT_DOUBLE},
    {Property::Volume, "volume", MPV_FORMAT_DOUBLE},
    {Property::Mute, "mute", MPV_FORMAT_FLAG},
    {Property::Speed, "speed", MPV_FORMAT_DOUBLE},
    {Property::Zoom, "video-zoom", MPV_FORMAT_DOUBLE},
    {Property::Title, "media-title", MPV_FORMAT_STRING},
    {Property::Tracks, "track-list", MPV_FORMAT_NONE},
    {Property::PausedForCache, "paused-for-cache", MPV_FORMAT_FLAG},
    {Property::CacheBufferingState, "cache-buffering-state", MPV_FORMAT_INT64},
    {Property::EofReached, "eof-reached", MPV_FORMAT_FLAG},
};

void clear_stream_properties(mpv_handle* mpv) {
    mpv_set_property_string(mpv, "referrer", "");
    mpv_set_property_string(mpv, "user-agent", "");
    mpv_set_property_string(mpv, "http-header-fields", "");
    mpv_set_property_string(mpv, "force-media-title", "");
}
}

MpvEngine::~MpvEngine() {
    shutdown();
}

void MpvEngine::wakeup_trampoline(void* ctx) {
    static_cast<MpvEngine*>(ctx)->request_wakeup();
}

void MpvEngine::request_wakeup() {
    if (!wakeup_queued_.exchange(true, std::memory_order_relaxed) &&
        (!on_wakeup_ || !on_wakeup_())) {
        wakeup_queued_.store(false, std::memory_order_relaxed);
    }
}

void MpvEngine::observe_properties() {
    for (const auto& property : observations) {
        mpv_observe_property(mpv_, static_cast<uint64_t>(property.id), property.name, property.format);
    }
}

void MpvEngine::finish_stream_confirmation(bool playing) {
    const auto id = std::exchange(stream_confirmation_id_, 0);
    stream_load_command_ = 0;
    stream_entry_id_ = 0;
    if (id && on_stream_confirmation) on_stream_confirmation(id, playing);
}

void MpvEngine::shutdown() {
    hls_loader_.stop();
    previous_quality_.reset();
    finish_stream_confirmation(false);
    if (initializer_.joinable()) {
        initializer_.join();
        if (prepared_) mpv_terminate_destroy(std::exchange(prepared_, nullptr));
    }
    if (mpv_) {
        mpv_set_wakeup_callback(mpv_, nullptr, nullptr);
        mpv_terminate_destroy(mpv_);
        mpv_ = nullptr;
    }
    on_wakeup_ = {};
    wakeup_queued_.store(false, std::memory_order_relaxed);
    pending_requests_.clear();
    close_log_file();
    state_ = {};
    eof_ = {};
    remote_media_ = false;
    observing_stream_cache_ = false;
    log_disk_cache_pending_ = false;
}

void MpvEngine::process_events() {
    if (!mpv_) return;

    // A producer can schedule another drain as soon as the UI handles this one.
    wakeup_queued_.store(false, std::memory_order_relaxed);
    constexpr unsigned batch_limit = 128;
    unsigned processed = 0;
    bool changed = false;
    bool tracks_changed = false;
    if (auto tracks = hls_loader_.take_result()) {
        hls_tracks_ = std::move(*tracks);
        tracks_changed = true;
    }
    bool chapters_changed = false;
    for (; processed < batch_limit; ++processed) {
        mpv_event* ev = mpv_wait_event(mpv_, 0.0);
        if (!ev || ev->event_id == MPV_EVENT_NONE) break;

        switch (ev->event_id) {
            case MPV_EVENT_COMMAND_REPLY:
            case MPV_EVENT_SET_PROPERTY_REPLY: {
                const auto request = pending_requests_.extract(ev->reply_userdata);
                if (!request.empty() && ev->error < 0) {
                    log_async_error(ev->reply_userdata, request.mapped(), "reply", ev->error);
                }
                if (stream_load_command_ && ev->reply_userdata == stream_load_command_ &&
                    ev->event_id == MPV_EVENT_COMMAND_REPLY) {
                    const auto* command = static_cast<const mpv_event_command*>(ev->data);
                    if (ev->error >= 0 && command && command->result.format == MPV_FORMAT_NODE_MAP) {
                        const auto* list = command->result.u.list;
                        for (int i = 0; i < list->num; ++i) {
                            if (std::string_view(list->keys[i]) == "playlist_entry_id" &&
                                list->values[i].format == MPV_FORMAT_INT64) {
                                stream_entry_id_ = list->values[i].u.int64;
                                break;
                            }
                        }
                    }
                    if (!stream_entry_id_) {
                        finish_stream_confirmation(false);
                        if (!restore_quality() && on_playback_error) on_playback_error(true);
                    }
                }
                break;
            }
            case MPV_EVENT_LOG_MESSAGE: {
                auto* log_msg = static_cast<mpv_event_log_message*>(ev->data);
                handle_log_message(log_msg);
                break;
            }
            case MPV_EVENT_END_FILE: {
                const auto* end = static_cast<const mpv_event_end_file*>(ev->data);
                bool quality_restored = false;
                if (end && stream_entry_id_ && end->playlist_entry_id == stream_entry_id_) {
                    if (end->playlist_insert_num_entries > 0) {
                        stream_entry_id_ = end->playlist_insert_id;
                    } else {
                        finish_stream_confirmation(false);
                        if (end->reason == MPV_END_FILE_REASON_ERROR) {
                            quality_restored = restore_quality();
                        } else {
                            previous_quality_.reset();
                        }
                    }
                }
                if (end && end->reason == MPV_END_FILE_REASON_ERROR) {
                    log_stream_ << "[error] Playback failed: " << mpv_error_string(end->error) << '\n' << std::flush;
                    if (!quality_restored && on_playback_error) on_playback_error(remote_media_);
                }
                current_entry_id_ = 0;
                clear_media_state();
                changed = true;
                break;
            }
            case MPV_EVENT_START_FILE: {
                const auto* start = static_cast<const mpv_event_start_file*>(ev->data);
                current_entry_id_ = start ? start->playlist_entry_id : 0;
                clear_media_state();
                changed = true;
                break;
            }
            case MPV_EVENT_PLAYBACK_RESTART: {
                if (stream_entry_id_ && current_entry_id_ == stream_entry_id_) {
                    previous_quality_.reset();
                    finish_stream_confirmation(true);
                }
                if (first_playback_) {
                    first_playback_ = false;
                    log_stream_ << "[startup] playback_ms=" << startup_ms() << '\n';
                    if (on_first_playback) on_first_playback();
                }
                log_disk_cache();
                if (log_stream_.is_open()) {
                    log_stream_ << "[info] Playback restarted\n" << std::flush;
                }
                break;
            }
            case MPV_EVENT_FILE_LOADED: {
                if (check_local_resume_) {
                    check_local_resume_ = false;
                    double position = 0.0;
                    double duration = 0.0;
                    if (mpv_get_property(mpv_, "time-pos", MPV_FORMAT_DOUBLE, &position) >= 0 &&
                        mpv_get_property(mpv_, "duration", MPV_FORMAT_DOUBLE, &duration) >= 0 &&
                        completed_position(position, duration)) {
                        // Correct legacy resume data before playback can reach EOF.
                        delete_watch_later(local_path_);
                        const char* seek[] = {"seek", "0", "absolute+exact", nullptr};
                        mpv_command(mpv_, seek);
                    }
                }
                // Existing watch-later files can still contain old volume and speed.
                if (on_file_loaded) on_file_loaded();
                state_.has_media = true;
                tracks_changed = true;
                chapters_changed = true;
                changed = true;
                break;
            }
            case MPV_EVENT_PROPERTY_CHANGE:
                if (static_cast<Property>(ev->reply_userdata) == Property::Tracks) {
                    tracks_changed = true;
                    break;
                }
                changed |= apply_property(ev->reply_userdata,
                    static_cast<const mpv_event_property*>(ev->data));
                break;
            default:
                break;
        }
    }

    // track-list and FILE_LOADED commonly arrive in the same drain. Avoid
    // synchronous reads for empty media and repeated reads for a single file.
    if (state_.has_media && tracks_changed) {
        refresh_tracks();
        changed = true;
    }
    if (state_.has_media && chapters_changed) refresh_chapters();
    if (processed == batch_limit) request_wakeup();
    if (changed && on_state_changed) {
        on_state_changed();
    }
    if (eof_.take_pending() && on_eof_reached) on_eof_reached();
}

void MpvEngine::clear_media_state() {
    state_.has_media = false;
    state_.paused_for_cache = false;
    state_.cache_buffering_state = 100;
    eof_ = {};
    state_.time_pos = 0.0;
    state_.duration = 0.0;
    state_.audio_tracks.clear();
    state_.sub_tracks.clear();
    state_.chapters.clear();
    state_.qualities.clear();
    state_.cache_ranges.clear();
}

bool MpvEngine::apply_property(uint64_t id, const mpv_event_property* event) {
    if (!event) return false;
    const auto property = static_cast<Property>(id);
    if (property == Property::StreamCache) {
        if (!observing_stream_cache_ || !state_.has_media) return false;
        return update_cache_ranges(event->format == MPV_FORMAT_NODE
            ? static_cast<const mpv_node*>(event->data) : nullptr);
    }
    if (!event->data) return false;

    if (event->format == MPV_FORMAT_FLAG) {
        const bool enabled = *static_cast<const int*>(event->data) != 0;
        if (property == Property::Pause) state_.paused = enabled;
        else if (property == Property::Mute) state_.muted = enabled;
        else if (property == Property::PausedForCache) state_.paused_for_cache = enabled;
        else if (property == Property::EofReached) {
            eof_.observe(enabled, state_.has_media);
            return false;
        } else return false;
        return true;
    }
    if (event->format == MPV_FORMAT_INT64 && property == Property::CacheBufferingState) {
        state_.cache_buffering_state = std::clamp<int64_t>(*static_cast<const int64_t*>(event->data), 0, 100);
        return true;
    }
    if (event->format == MPV_FORMAT_STRING && property == Property::Title) {
        const auto* title = *static_cast<char* const*>(event->data);
        if (!title || remote_media_) return false;
        state_.media_title = utf8_to_utf16(title);
        return true;
    }
    if (event->format != MPV_FORMAT_DOUBLE) return false;
    const double value = *static_cast<const double*>(event->data);
    if (!std::isfinite(value)) return false;
    switch (property) {
        case Property::Position: state_.time_pos = value; break;
        case Property::Duration: state_.duration = value; break;
        case Property::Volume: state_.volume = value; break;
        case Property::Speed: state_.speed = clamp_playback_speed(value); break;
        case Property::Zoom: state_.zoom = value; break;
        default: return false;
    }
    return true;
}

void MpvEngine::load_file(const PlaylistItem& item) {
    if (!mpv_ || item.path.empty()) return;
    stream_owner_id_ = 0;
    hls_loader_.cancel();
    hls_tracks_.clear();
    stream_bitrate_ = 0;
    previous_quality_.reset();
    finish_stream_confirmation(false);
    // Reset per-stream headers/title so they never leak into subsequent local files or plain URLs.
    clear_stream_properties(mpv_);
    stream_ = {};

    check_local_resume_ = !item.remote;
    local_path_ = item.remote ? L"" : item.path;
    const std::string utf8 = utf16_to_utf8(item.path);
    const char* local[] = {"loadfile", utf8.c_str(), "replace", nullptr};
    const char* network[] = {"loadfile", utf8.c_str(), "replace", "-1",
        "cache=yes,cache-on-disk=yes,demuxer-cache-unlink-files=whendone,tls-verify=yes",
        nullptr};
    const int result = submit_command(item.remote ? network : local);
    if (result < 0) {
        if (on_playback_error) on_playback_error(item.remote);
        return;
    }
    clear_media_state();
    if (observing_stream_cache_) {
        mpv_unobserve_property(mpv_, static_cast<uint64_t>(Property::StreamCache));
        observing_stream_cache_ = false;
    }
    remote_media_ = item.remote;
    log_disk_cache_pending_ = remote_media_;
    state_.media_title = item.title;
    if (item.remote && is_hls_url(item.path)) {
        stream_.url = item.path;
        stream_.title = item.title;
        load_hls_variants(stream_);
    }
}

bool MpvEngine::cancel_stream(uint64_t id) {
    if (!mpv_ || !id || stream_owner_id_ != id) return false;
    stream_owner_id_ = 0;
    hls_loader_.cancel();
    hls_tracks_.clear();
    finish_stream_confirmation(false);
    previous_quality_.reset();
    const char* stop[] = {"stop", nullptr};
    mpv_command(mpv_, stop);
    clear_media_state();
    stream_ = {};
    return true;
}

void MpvEngine::load_stream(const MediaOpenRequest& req) {
    if (!mpv_ || req.url.empty()) return;
    hls_loader_.cancel();
    hls_tracks_.clear();
    stream_bitrate_ = 0;
    check_local_resume_ = false;
    local_path_.clear();

    previous_quality_.reset();
    finish_stream_confirmation(false);
    stream_confirmation_id_ = req.confirmation_id;
    stream_owner_id_ = req.confirmation_id;
    const std::wstring display_title = !req.title.empty() ? req.title : req.url;
    const std::string ref_u8 = utf16_to_utf8(req.referer);
    const std::string ua_u8 = utf16_to_utf8(req.user_agent);
    const std::string title_u8 = utf16_to_utf8(display_title);

    mpv_set_property_string(mpv_, "referrer", ref_u8.c_str());
    mpv_set_property_string(mpv_, "user-agent", ua_u8.c_str());
    mpv_set_property_string(mpv_, "force-media-title", title_u8.c_str());

    std::vector<std::string> headers;
    if (!req.origin.empty()) headers.push_back("Origin: " + utf16_to_utf8(req.origin));
    if (!req.cookie.empty()) headers.push_back("Cookie: " + utf16_to_utf8(req.cookie));

    if (headers.empty()) {
        mpv_set_property_string(mpv_, "http-header-fields", "");
    } else {
        std::vector<mpv_node> nodes(headers.size());
        for (size_t i = 0; i < headers.size(); ++i) {
            nodes[i].format = MPV_FORMAT_STRING;
            nodes[i].u.string = const_cast<char*>(headers[i].c_str());
        }
        mpv_node_list list{};
        list.num = static_cast<int>(nodes.size());
        list.values = nodes.data();

        mpv_node arr{};
        arr.format = MPV_FORMAT_NODE_ARRAY;
        arr.u.list = &list;
        mpv_set_property(mpv_, "http-header-fields", MPV_FORMAT_NODE, &arr);
    }

    stream_ = req;
    start_stream(0.0, 0);
    load_hls_variants(req);
}

// `position` resumes after a quality switch; `hls_bitrate` picks a variant of a
// master playlist (0 keeps mpv's default, the best one).
void MpvEngine::load_hls_variants(const MediaOpenRequest& request) {
    if (request.variants.size() > 1 || !is_hls_url(request.url)) return;
    hls_loader_.request(request, [this] { request_wakeup(); });
}

void MpvEngine::start_stream(double position, int64_t hls_bitrate) {
    const std::string url_u8 = utf16_to_utf8(stream_.url);
    std::string options = "cache=yes,cache-on-disk=yes,demuxer-cache-unlink-files=whendone,demuxer-seekable-cache=yes,hr-seek=no,tls-verify=yes";
    if (position > 0.0) options += std::format(",start={:.3f}", position);
    if (hls_bitrate > 0) options += std::format(",hls-bitrate={}", hls_bitrate);
    const char* cmd[] = {"loadfile", url_u8.c_str(), "replace", "-1", options.c_str(), nullptr};
    const bool track_load = stream_confirmation_id_ || previous_quality_;
    const int result = submit_command(cmd, track_load ? &stream_load_command_ : nullptr);
    if (result < 0) {
        finish_stream_confirmation(false);
        if (restore_quality()) return;
        clear_stream_properties(mpv_);
        if (on_playback_error) on_playback_error(true);
        return;
    }

    stream_bitrate_ = hls_bitrate;
    clear_media_state();
    if (!observing_stream_cache_) {
        observing_stream_cache_ = mpv_observe_property(mpv_, static_cast<uint64_t>(Property::StreamCache),
            "demuxer-cache-state", MPV_FORMAT_NODE) >= 0;
    }
    remote_media_ = true;
    log_disk_cache_pending_ = false;
    state_.media_title = stream_.title.empty() ? stream_.url : stream_.title;
}

bool MpvEngine::restore_quality() {
    auto previous = std::exchange(previous_quality_, std::nullopt);
    if (!previous) return false;

    stream_.url = std::move(previous->url);
    if (on_quality_switch_failed) on_quality_switch_failed();
    start_stream(previous->position, previous->bitrate);
    return true;
}

void MpvEngine::select_quality(size_t index) {
    if (!mpv_ || previous_quality_ || index >= state_.qualities.size()) return;
    const QualityOption choice = state_.qualities[index];
    if (choice.selected) return;
    // Live streams have no duration and resume at the live edge.
    const double position = state_.duration > 0.0 ? state_.time_pos : 0.0;

    if (!choice.url.empty() || (choice.bitrate > 0 && !stream_.url.empty())) {
        finish_stream_confirmation(false);
        previous_quality_ = PreviousQuality{stream_.url, position, stream_bitrate_};
        if (!choice.url.empty()) stream_.url = choice.url;
        // Reopening selects the matching audio too and stops the old download.
        start_stream(position, choice.url.empty() ? choice.bitrate : 0);
    } else {
        int64_t id = choice.video_id;
        submit_property("vid", MPV_FORMAT_INT64, &id);
    }
}
