#include "mpv_engine.hpp"

#include <mpv/client.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string_view>

#include "app_config.hpp"
#include "ipc_bridge.hpp"
#include "win_util.hpp"
#include "playback_options.hpp"
#include "playlist_model.hpp"

namespace fs = std::filesystem;

namespace {
enum class Property : uint64_t {
    Pause = 1, Position, Duration, Volume, Mute, Speed, Zoom, Title, Tracks,
    PausedForCache, CacheBufferingState, EofReached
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

bool MpvEngine::init(HWND video_hwnd, std::function<bool()> on_wakeup) {
    shutdown();
    on_wakeup_ = std::move(on_wakeup);

    init_log_file();
    mpv_ = mpv_create();
    if (!mpv_) {
        log_stream_ << "[error] mpv_create failed\n" << std::flush;
        return false;
    }

    int64_t wid = reinterpret_cast<intptr_t>(video_hwnd);
    mpv_set_option(mpv_, "wid", MPV_FORMAT_INT64, &wid);
    mpv_set_option_string(mpv_, "config", "yes");
    mpv_set_option_string(mpv_, "osc", "no");
    mpv_set_option_string(mpv_, "osd-bar", "no");
    mpv_set_option_string(mpv_, "input-default-bindings", "no");
    mpv_set_option_string(mpv_, "input-vo-keyboard", "no");
    mpv_set_option_string(mpv_, "keep-open", "yes");

    const std::string wl_dir = utf16_to_utf8(AppConfig::watch_later_dir());
    mpv_set_option_string(mpv_, "watch-later-directory", wl_dir.c_str());

    const auto cache_dir = utf16_to_utf8((fs::path(AppConfig::config_dir()) / L"stream_cache").wstring());
    mpv_set_option_string(mpv_, "demuxer-cache-dir", cache_dir.c_str());

    const int result = mpv_initialize(mpv_);
    if (result < 0) {
        log_stream_ << "[error] mpv_initialize: " << mpv_error_string(result) << '\n' << std::flush;
        mpv_terminate_destroy(mpv_);
        mpv_ = nullptr;
        return false;
    }

    mpv_request_log_messages(mpv_, "warn");

    for (const auto& property : observations) {
        mpv_observe_property(mpv_, static_cast<uint64_t>(property.id), property.name, property.format);
    }

    mpv_set_wakeup_callback(mpv_, &MpvEngine::wakeup_trampoline, this);
    return true;
}

void MpvEngine::shutdown() {
    if (mpv_) {
        mpv_set_wakeup_callback(mpv_, nullptr, nullptr);
        mpv_terminate_destroy(mpv_);
        mpv_ = nullptr;
    }
    on_wakeup_ = {};
    wakeup_queued_.store(false, std::memory_order_relaxed);
    close_log_file();
    state_ = {};
    eof_ = {};
    remote_media_ = false;
    log_disk_cache_pending_ = false;
}

void MpvEngine::process_events() {
    if (!mpv_) return;

    // A producer can schedule another drain as soon as the UI handles this one.
    wakeup_queued_.store(false, std::memory_order_relaxed);
    constexpr unsigned batch_limit = 128;
    unsigned processed = 0;
    bool changed = false;
    for (; processed < batch_limit; ++processed) {
        mpv_event* ev = mpv_wait_event(mpv_, 0.0);
        if (!ev || ev->event_id == MPV_EVENT_NONE) break;

        switch (ev->event_id) {
            case MPV_EVENT_LOG_MESSAGE: {
                auto* log_msg = static_cast<mpv_event_log_message*>(ev->data);
                handle_log_message(log_msg);
                break;
            }
            case MPV_EVENT_END_FILE: {
                const auto* end = static_cast<const mpv_event_end_file*>(ev->data);
                if (end && end->reason == MPV_END_FILE_REASON_ERROR) {
                    log_stream_ << "[error] Playback failed: " << mpv_error_string(end->error) << '\n' << std::flush;
                    if (on_playback_error) on_playback_error(remote_media_);
                }
                [[fallthrough]];
            }
            case MPV_EVENT_START_FILE:
                clear_media_state();
                changed = true;
                break;
            case MPV_EVENT_PLAYBACK_RESTART: {
                log_disk_cache();
                if (log_stream_.is_open()) {
                    log_stream_ << "[info] Playback restarted\n" << std::flush;
                }
                break;
            }
            case MPV_EVENT_FILE_LOADED: {
                state_.has_media = true;
                refresh_tracks();
                refresh_chapters();
                changed = true;
                break;
            }
            case MPV_EVENT_PROPERTY_CHANGE:
                changed |= apply_property(ev->reply_userdata,
                    static_cast<const mpv_event_property*>(ev->data));
                break;
            default:
                break;
        }
    }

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
}

bool MpvEngine::apply_property(uint64_t id, const mpv_event_property* event) {
    if (!event) return false;
    const auto property = static_cast<Property>(id);
    if (property == Property::Tracks) {
        refresh_tracks();
        return true;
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

void MpvEngine::load_file(const PlaylistItem& item, bool disk_cache) {
    if (!mpv_ || item.path.empty()) return;
    // Reset per-stream headers/title so they never leak into subsequent local files or plain URLs.
    mpv_set_property_string(mpv_, "referrer", "");
    mpv_set_property_string(mpv_, "user-agent", "");
    mpv_set_property_string(mpv_, "http-header-fields", "");
    mpv_set_property_string(mpv_, "force-media-title", "");

    const std::string utf8 = utf16_to_utf8(item.path);
    const char* local[] = {"loadfile", utf8.c_str(), "replace", nullptr};
    const char* network[] = {"loadfile", utf8.c_str(), "replace", "-1",
        disk_cache
            ? "cache=yes,cache-on-disk=yes,demuxer-cache-unlink-files=whendone,tls-verify=yes"
            : "cache=yes,cache-on-disk=no,tls-verify=yes",
        nullptr};
    const int result = mpv_command_async(mpv_, 0, item.remote ? network : local);
    if (result < 0) {
        log_stream_ << "[error] loadfile: " << mpv_error_string(result) << '\n' << std::flush;
        if (on_playback_error) on_playback_error(item.remote);
        return;
    }
    clear_media_state();
    remote_media_ = item.remote;
    log_disk_cache_pending_ = remote_media_ && disk_cache;
    state_.media_title = item.title;
}

void MpvEngine::load_stream(const MediaOpenRequest& req) {
    if (!mpv_ || req.url.empty()) return;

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

    const std::string url_u8 = utf16_to_utf8(req.url);
    const char* cmd[] = {
        "loadfile", url_u8.c_str(), "replace", "-1",
        "cache=yes,cache-on-disk=no,demuxer-seekable-cache=yes,hr-seek=no,tls-verify=yes",
        nullptr
    };
    const int result = mpv_command_async(mpv_, 0, cmd);
    if (result < 0) {
        log_stream_ << "[error] loadfile(stream): " << mpv_error_string(result) << '\n' << std::flush;
        if (on_playback_error) on_playback_error(true);
        return;
    }

    clear_media_state();
    remote_media_ = true;
    log_disk_cache_pending_ = false;
    state_.media_title = display_title;
}
