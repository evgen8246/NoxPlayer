#include "mpv_engine.hpp"

#include <mpv/client.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <vector>

#include "playback_options.hpp"
#include "win_util.hpp"
#include "upscaler_shaders.hpp"

int MpvEngine::submit_command(const char** command, uint64_t* request_id) {
    const uint64_t id = ++next_request_id_;
    const int result = mpv_command_async(mpv_, id, command);
    if (result < 0) {
        log_async_error(id, command[0], "submission", result);
    } else {
        pending_requests_.emplace(id, command[0]);
        if (request_id) *request_id = id;
    }
    return result;
}

void MpvEngine::submit_property(const char* name, int format, void* value) {
    const uint64_t id = ++next_request_id_;
    const int result = mpv_set_property_async(mpv_, id, name, static_cast<mpv_format>(format), value);
    if (result < 0) {
        log_async_error(id, name, "submission", result);
    } else {
        pending_requests_.emplace(id, name);
    }
}

void MpvEngine::log_async_error(uint64_t id, const char* operation, const char* stage, int error) {
    log_stream_ << "[error] mpv " << operation << " request " << id << ' '
                << stage << ": " << mpv_error_string(error) << '\n' << std::flush;
}

void MpvEngine::toggle_pause() {
    set_pause(!state_.paused);
}

void MpvEngine::set_pause(bool paused) {
    if (!mpv_) return;
    int flag = paused ? 1 : 0;
    submit_property("pause", MPV_FORMAT_FLAG, &flag);
}

void MpvEngine::seek_relative(double delta_sec) {
    if (!mpv_) return;
    const std::string val = std::format("{:.2f}", delta_sec);
    const char* cmd[] = {"seek", val.c_str(), "relative", nullptr};
    submit_command(cmd);
}

void MpvEngine::seek_absolute(double sec, bool exact) {
    if (!mpv_) return;
    const std::string val = std::format("{:.3f}", std::max(0.0, sec));
    // On HLS/remote streams, exact seeking often lands mid-GOP without SPS/PPS and stalls the decoder.
    const char* mode = (!remote_media_ && exact) ? "absolute+exact" : "absolute+keyframes";
    const char* cmd[] = {"seek", val.c_str(), mode, nullptr};
    submit_command(cmd);
}

void MpvEngine::seek_fraction(double frac, bool exact) {
    if (state_.duration <= 0.0) return;
    seek_absolute(std::clamp(frac, 0.0, 1.0) * state_.duration, exact);
}

void MpvEngine::step_chapter(int delta) {
    if (!mpv_) return;
    const std::string val = std::to_string(delta);
    const char* cmd[] = {"add", "chapter", val.c_str(), nullptr};
    submit_command(cmd);
}

void MpvEngine::set_volume(double vol) {
    if (!mpv_) return;
    double v = clamp_volume(vol);
    submit_property("volume", MPV_FORMAT_DOUBLE, &v);
}

void MpvEngine::toggle_mute() {
    if (!mpv_) return;
    int flag = state_.muted ? 0 : 1;
    submit_property("mute", MPV_FORMAT_FLAG, &flag);
}

void MpvEngine::set_speed(double speed) {
    if (!mpv_) return;
    double s = clamp_playback_speed(speed);
    submit_property("speed", MPV_FORMAT_DOUBLE, &s);
}

void MpvEngine::apply_global_audio_settings(double volume, double speed) {
    if (!mpv_) return;
    double level = clamp_volume(volume);
    double rate = clamp_playback_speed(speed);
    mpv_set_property(mpv_, "volume", MPV_FORMAT_DOUBLE, &level);
    mpv_set_property(mpv_, "speed", MPV_FORMAT_DOUBLE, &rate);
}

void MpvEngine::set_ram_cache_mb(int total_mb) {
    if (!mpv_) return;
    const auto& preset = ram_cache_preset(total_mb);
    const std::string fwd = std::format("{}MiB", preset.forward_mb());
    const std::string back = std::format("{}MiB", preset.backward_mb());
    const std::string readahead = std::to_string(preset.readahead_seconds);
    mpv_set_property_string(mpv_, "demuxer-max-bytes", fwd.c_str());
    mpv_set_property_string(mpv_, "demuxer-max-back-bytes", back.c_str());
    mpv_set_property_string(mpv_, "demuxer-readahead-secs", readahead.c_str());
}

bool MpvEngine::set_upscaler_preset(int preset) {
    if (!mpv_) return false;
    const int p = clamp_upscaler_preset(preset);
    std::vector<std::string> filenames;
    if (p != 0) {
        const std::wstring exe = current_exe_path();
        if (exe.empty()) return false;
        const auto shader_dir = std::filesystem::path(exe).parent_path() / L"shaders";
        const auto paths = media::upscaler_shader_paths(shader_dir, p);
        if (!paths) return false;

        filenames.reserve(paths->size());
        for (const auto& path : *paths) filenames.push_back(utf16_to_utf8(path.wstring()));
    }

    std::vector<mpv_node> entries;
    entries.reserve(filenames.size());
    for (auto& filename : filenames) {
        mpv_node entry{};
        entry.format = MPV_FORMAT_STRING;
        entry.u.string = filename.data();
        entries.push_back(entry);
    }

    mpv_node_list list{};
    list.num = static_cast<int>(entries.size());
    list.values = entries.data();
    mpv_node shaders{};
    shaders.format = MPV_FORMAT_NODE_ARRAY;
    shaders.u.list = &list;
    return mpv_set_property(mpv_, "glsl-shaders", MPV_FORMAT_NODE, &shaders) >= 0;
}

void MpvEngine::set_zoom(double zoom) {
    if (!mpv_) return;
    double z = clamp_zoom(zoom);
    submit_property("video-zoom", MPV_FORMAT_DOUBLE, &z);
}

void MpvEngine::adjust_zoom(double delta) {
    set_zoom(state_.zoom + delta);
}

void MpvEngine::select_audio_track(int64_t id) {
    if (!mpv_) return;
    submit_property("aid", MPV_FORMAT_INT64, &id);
}

void MpvEngine::select_sub_track(int64_t id) {
    if (!mpv_) return;
    if (id <= 0) {
        mpv_set_property_string(mpv_, "sid", "no");
    } else {
        submit_property("sid", MPV_FORMAT_INT64, &id);
    }
}

void MpvEngine::add_external_sub(std::wstring_view path) {
    if (!mpv_ || path.empty()) return;
    const std::string utf8 = utf16_to_utf8(path);
    const char* cmd[] = {"sub-add", utf8.c_str(), "select", nullptr};
    submit_command(cmd);
}

void MpvEngine::delete_watch_later(const std::wstring& path) {
    if (!mpv_ || path.empty()) return;
    const std::string utf8 = utf16_to_utf8(path);
    const char* cmd[] = {"delete-watch-later-config", utf8.c_str(), nullptr};
    mpv_command(mpv_, cmd);
}

void MpvEngine::write_watch_later() {
    if (!mpv_ || !state_.has_media) return;
    const char* cmd[] = {"write-watch-later-config", nullptr};
    mpv_command(mpv_, cmd);
}
