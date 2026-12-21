#include "mpv_engine.hpp"

#include <mpv/client.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <string_view>

#include "app_config.hpp"
#include "ipc_bridge.hpp"
#include "win_util.hpp"
#include "http_media_url.hpp"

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

void MpvEngine::init_log_file() {
    if (log_stream_.is_open()) return;

    const fs::path path = fs::path(AppConfig::config_dir()) / L"mpv.log";

    std::error_code ec;
    if (fs::exists(path, ec) && fs::file_size(path, ec) > 2 * 1024 * 1024) {
        const fs::path backup = path.parent_path() / L"mpv.log.old";
        fs::remove(backup, ec);
        if (!ec) {
            fs::rename(path, backup, ec);
        }
    }

    log_stream_.open(path, std::ios::binary | std::ios::app);
    if (log_stream_.is_open()) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        log_stream_ << std::format(
            "\n=== NoxPlayer session {:04}-{:02}-{:02} {:02}:{:02}:{:02} ===\n",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond
        );
        log_stream_.flush();
    }
}

void MpvEngine::close_log_file() {
    if (log_stream_.is_open()) {
        log_stream_.flush();
        log_stream_.close();
    }
}

void MpvEngine::handle_log_message(const mpv_event_log_message* msg) {
    if (!msg || !msg->text || msg->log_level > MPV_LOG_LEVEL_WARN) return;

    std::string_view text(msg->text);
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
        text.remove_suffix(1);
    }
    if (text.empty()) return;

    SYSTEMTIME st{};
    GetLocalTime(&st);

    const char* prefix = msg->prefix ? msg->prefix : "mpv";
    const char* level = msg->level ? msg->level : "warn";

    if (!log_stream_.is_open()) return;

    log_stream_ << std::format(
        "[{:02}:{:02}:{:02}.{:03}] [{}] [{}] {}\n",
        st.wHour, st.wMinute, st.wSecond, st.wMilliseconds,
        level, prefix, text
    );
    if (msg->log_level <= MPV_LOG_LEVEL_ERROR) {
        log_stream_.flush();
    }
}

void MpvEngine::log_disk_cache() {
    if (!log_disk_cache_pending_ || !log_stream_.is_open()) return;
    log_disk_cache_pending_ = false;

    mpv_node cache{};
    if (mpv_get_property(mpv_, "demuxer-cache-state", MPV_FORMAT_NODE, &cache) < 0) {
        log_stream_ << "[warn] Network cache state unavailable\n" << std::flush;
        return;
    }
    int64_t bytes = -1;
    if (cache.format == MPV_FORMAT_NODE_MAP && cache.u.list) {
        const auto& entries = *cache.u.list;
        for (int i = 0; i < entries.num; ++i) {
            if (std::string_view(entries.keys[i]) == "file-cache-bytes" &&
                entries.values[i].format == MPV_FORMAT_INT64) {
                bytes = entries.values[i].u.int64;
                break;
            }
        }
    }
    mpv_free_node_contents(&cache);
    if (bytes >= 0) {
        log_stream_ << "[info] Network disk cache active (" << bytes << " bytes)\n" << std::flush;
    } else {
        log_stream_ << "[warn] Network disk cache unavailable for this stream\n" << std::flush;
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
    if (eof_pending_callback_) {
        eof_pending_callback_ = false;
        if (on_eof_reached) on_eof_reached();
    }
}

void MpvEngine::clear_media_state() {
    state_.has_media = false;
    state_.paused_for_cache = false;
    state_.cache_buffering_state = 100;
    eof_notified_ = false;
    eof_pending_callback_ = false;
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
            if (enabled && state_.has_media && !eof_notified_) {
                eof_notified_ = true;
                eof_pending_callback_ = true;
            } else if (!enabled) {
                eof_notified_ = false;
            }
            return false;
        }
        else return false;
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

void MpvEngine::load_file(std::wstring_view path, bool disk_cache) {
    if (!mpv_ || path.empty()) return;
    // Reset per-stream headers/title so they never leak into subsequent local files or plain URLs.
    mpv_set_property_string(mpv_, "referrer", "");
    mpv_set_property_string(mpv_, "user-agent", "");
    mpv_set_property_string(mpv_, "http-header-fields", "");
    mpv_set_property_string(mpv_, "force-media-title", "");

    const std::string utf8 = utf16_to_utf8(path);
    const auto url = media::parse_http_media_url(path);
    const char* local[] = {"loadfile", utf8.c_str(), "replace", nullptr};
    const char* network[] = {"loadfile", utf8.c_str(), "replace", "-1",
        disk_cache
            ? "cache=yes,cache-on-disk=yes,demuxer-cache-unlink-files=whendone,tls-verify=yes"
            : "cache=yes,cache-on-disk=no,tls-verify=yes",
        nullptr};
    const int result = mpv_command_async(mpv_, 0, url ? network : local);
    if (result < 0) {
        log_stream_ << "[error] loadfile: " << mpv_error_string(result) << '\n' << std::flush;
        if (on_playback_error) on_playback_error(url.has_value());
        return;
    }
    clear_media_state();
    remote_media_ = url.has_value();
    log_disk_cache_pending_ = remote_media_ && disk_cache;
    state_.media_title = url ? std::wstring(media::url_display_title(*url)) : fs::path(path).filename().wstring();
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

void MpvEngine::toggle_pause() {
    set_pause(!state_.paused);
}

void MpvEngine::set_pause(bool paused) {
    if (!mpv_) return;
    int flag = paused ? 1 : 0;
    mpv_set_property_async(mpv_, 0, "pause", MPV_FORMAT_FLAG, &flag);
}

void MpvEngine::seek_relative(double delta_sec) {
    if (!mpv_) return;
    const std::string val = std::format("{:.2f}", delta_sec);
    const char* cmd[] = {"seek", val.c_str(), "relative", nullptr};
    mpv_command_async(mpv_, 0, cmd);
}

void MpvEngine::seek_absolute(double sec, bool exact) {
    if (!mpv_) return;
    const std::string val = std::format("{:.3f}", std::max(0.0, sec));
    // On HLS/remote streams, exact seeking often lands mid-GOP without SPS/PPS and stalls the decoder.
    const char* mode = (!remote_media_ && exact) ? "absolute+exact" : "absolute+keyframes";
    const char* cmd[] = {"seek", val.c_str(), mode, nullptr};
    mpv_command_async(mpv_, 0, cmd);
}

void MpvEngine::seek_fraction(double frac, bool exact) {
    if (state_.duration <= 0.0) return;
    seek_absolute(std::clamp(frac, 0.0, 1.0) * state_.duration, exact);
}

void MpvEngine::step_chapter(int delta) {
    if (!mpv_) return;
    const std::string val = std::to_string(delta);
    const char* cmd[] = {"add", "chapter", val.c_str(), nullptr};
    mpv_command_async(mpv_, 0, cmd);
}

void MpvEngine::set_volume(double vol) {
    if (!mpv_) return;
    double v = std::clamp(vol, 0.0, 150.0);
    mpv_set_property_async(mpv_, 0, "volume", MPV_FORMAT_DOUBLE, &v);
}

void MpvEngine::adjust_volume(double delta) {
    set_volume(state_.volume + delta);
}

void MpvEngine::toggle_mute() {
    if (!mpv_) return;
    int flag = state_.muted ? 0 : 1;
    mpv_set_property_async(mpv_, 0, "mute", MPV_FORMAT_FLAG, &flag);
}

void MpvEngine::set_speed(double speed) {
    if (!mpv_) return;
    double s = clamp_playback_speed(speed);
    mpv_set_property_async(mpv_, 0, "speed", MPV_FORMAT_DOUBLE, &s);
}

void MpvEngine::set_ram_cache_mb(int total_mb) {
    if (!mpv_) return;
    const int normalized = AppConfig::normalize_ram_cache_mb(total_mb);
    const int64_t fwd_mb = (normalized * 3) / 4;
    const int64_t back_mb = normalized - fwd_mb;
    const int64_t readahead_sec = (normalized <= 64) ? 120 : (normalized <= 256 ? 300 : 600);

    const std::string fwd = std::format("{}MiB", fwd_mb);
    const std::string back = std::format("{}MiB", back_mb);
    const std::string readahead = std::to_string(readahead_sec);
    mpv_set_property_string(mpv_, "demuxer-max-bytes", fwd.c_str());
    mpv_set_property_string(mpv_, "demuxer-max-back-bytes", back.c_str());
    mpv_set_property_string(mpv_, "demuxer-readahead-secs", readahead.c_str());
}

void MpvEngine::set_zoom(double zoom) {
    if (!mpv_) return;
    double z = std::clamp(zoom, -1.0, 2.0);
    mpv_set_property_async(mpv_, 0, "video-zoom", MPV_FORMAT_DOUBLE, &z);
}

void MpvEngine::adjust_zoom(double delta) {
    set_zoom(state_.zoom + delta);
}

void MpvEngine::select_audio_track(int64_t id) {
    if (!mpv_) return;
    mpv_set_property_async(mpv_, 0, "aid", MPV_FORMAT_INT64, &id);
}

void MpvEngine::select_sub_track(int64_t id) {
    if (!mpv_) return;
    if (id <= 0) {
        mpv_set_property_string(mpv_, "sid", "no");
    } else {
        mpv_set_property_async(mpv_, 0, "sid", MPV_FORMAT_INT64, &id);
    }
}

void MpvEngine::add_external_sub(std::wstring_view path) {
    if (!mpv_ || path.empty()) return;
    const std::string utf8 = utf16_to_utf8(path);
    const char* cmd[] = {"sub-add", utf8.c_str(), "select", nullptr};
    mpv_command_async(mpv_, 0, cmd);
}

void MpvEngine::write_watch_later() {
    if (!mpv_ || !state_.has_media) return;
    const char* cmd[] = {"write-watch-later-config", nullptr};
    mpv_command(mpv_, cmd);
}

void MpvEngine::refresh_tracks() {
    state_.audio_tracks.clear();
    state_.sub_tracks.clear();
    if (!mpv_) return;

    mpv_node list{};
    if (mpv_get_property(mpv_, "track-list", MPV_FORMAT_NODE, &list) < 0) return;

    if (list.format == MPV_FORMAT_NODE_ARRAY && list.u.list) {
        for (int i = 0; i < list.u.list->num; ++i) {
            const mpv_node& item = list.u.list->values[i];
            if (item.format != MPV_FORMAT_NODE_MAP || !item.u.list) continue;

            TrackInfo t;
            int64_t ch_count = 0;
            for (int j = 0; j < item.u.list->num; ++j) {
                const char* key = item.u.list->keys[j];
                const mpv_node& val = item.u.list->values[j];
                if (!key) continue;

                if (strcmp(key, "id") == 0 && val.format == MPV_FORMAT_INT64) {
                    t.id = val.u.int64;
                } else if (strcmp(key, "type") == 0 && val.format == MPV_FORMAT_STRING && val.u.string) {
                    t.type = utf8_to_utf16(val.u.string);
                } else if (strcmp(key, "title") == 0 && val.format == MPV_FORMAT_STRING && val.u.string) {
                    t.title = utf8_to_utf16(val.u.string);
                } else if (strcmp(key, "lang") == 0 && val.format == MPV_FORMAT_STRING && val.u.string) {
                    t.lang = utf8_to_utf16(val.u.string);
                } else if (strcmp(key, "selected") == 0 && val.format == MPV_FORMAT_FLAG) {
                    t.selected = (val.u.flag != 0);
                } else if (strcmp(key, "demux-channel-count") == 0 && val.format == MPV_FORMAT_INT64) {
                    ch_count = val.u.int64;
                }
            }

            if (ch_count == 2) t.channels = L"Стерео";
            else if (ch_count == 6) t.channels = L"5.1";
            else if (ch_count == 8) t.channels = L"7.1";
            else if (ch_count == 1) t.channels = L"Моно";

            if (t.title.empty()) {
                t.title = !t.lang.empty() ? t.lang : std::format(L"Дорожка {}", t.id);
            }

            if (t.type == L"audio") state_.audio_tracks.push_back(std::move(t));
            else if (t.type == L"sub") state_.sub_tracks.push_back(std::move(t));
        }
    }
    mpv_free_node_contents(&list);
}

void MpvEngine::refresh_chapters() {
    state_.chapters.clear();
    if (!mpv_) return;

    mpv_node list{};
    if (mpv_get_property(mpv_, "chapter-list", MPV_FORMAT_NODE, &list) < 0) return;

    if (list.format == MPV_FORMAT_NODE_ARRAY && list.u.list) {
        for (int i = 0; i < list.u.list->num; ++i) {
            const mpv_node& item = list.u.list->values[i];
            if (item.format != MPV_FORMAT_NODE_MAP || !item.u.list) continue;
            ChapterInfo ch;
            for (int j = 0; j < item.u.list->num; ++j) {
                const char* key = item.u.list->keys[j];
                const mpv_node& val = item.u.list->values[j];
                if (!key) continue;
                if (strcmp(key, "time") == 0 && val.format == MPV_FORMAT_DOUBLE) {
                    ch.time = val.u.double_;
                } else if (strcmp(key, "title") == 0 && val.format == MPV_FORMAT_STRING && val.u.string) {
                    ch.title = utf8_to_utf16(val.u.string);
                }
            }
            state_.chapters.push_back(std::move(ch));
        }
    }
    mpv_free_node_contents(&list);
}
