#include "mpv_engine.hpp"

#include <mpv/client.h>

#include <algorithm>
#include <filesystem>
#include <format>
#include <initializer_list>

#include "playback_options.hpp"
#include "win_util.hpp"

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
    double v = clamp_volume(vol);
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
    const auto& preset = ram_cache_preset(total_mb);
    const std::string fwd = std::format("{}MiB", preset.forward_mb());
    const std::string back = std::format("{}MiB", preset.backward_mb());
    const std::string readahead = std::to_string(preset.readahead_seconds);
    mpv_set_property_string(mpv_, "demuxer-max-bytes", fwd.c_str());
    mpv_set_property_string(mpv_, "demuxer-max-back-bytes", back.c_str());
    mpv_set_property_string(mpv_, "demuxer-readahead-secs", readahead.c_str());
}

void MpvEngine::set_upscaler_preset(int preset) {
    if (!mpv_) return;
    const int p = clamp_upscaler_preset(preset);
    if (p == 0) {
        mpv_set_property_string(mpv_, "glsl-shaders", "");
        return;
    }

    const std::wstring exe = current_exe_path();
    if (exe.empty()) return;
    const std::filesystem::path shader_dir = std::filesystem::path(exe).parent_path() / L"shaders";

    auto join_shaders = [&](std::initializer_list<const wchar_t*> names) {
        std::string list;
        for (const wchar_t* name : names) {
            const auto path = shader_dir / name;
            std::error_code ec;
            if (!std::filesystem::exists(path, ec)) continue;
            if (!list.empty()) list.push_back(';');
            list += utf16_to_utf8(path.wstring());
        }
        return list;
    };

    std::string shaders;
    switch (p) {
        case 1: // Быстро
            shaders = join_shaders({
                L"Anime4K_Clamp_Highlights.glsl",
                L"Anime4K_Upscale_CNN_x2_M.glsl",
            });
            break;
        case 2: // Баланс
            shaders = join_shaders({
                L"Anime4K_Clamp_Highlights.glsl",
                L"Anime4K_Restore_CNN_M.glsl",
                L"Anime4K_Upscale_CNN_x2_M.glsl",
            });
            break;
        case 3: // Качество
            shaders = join_shaders({
                L"Anime4K_Clamp_Highlights.glsl",
                L"Anime4K_Restore_CNN_VL.glsl",
                L"Anime4K_Upscale_CNN_x2_VL.glsl",
            });
            break;
        case 4: // Максимум
            shaders = join_shaders({
                L"Anime4K_Clamp_Highlights.glsl",
                L"Anime4K_Restore_CNN_VL.glsl",
                L"Anime4K_Upscale_CNN_x2_VL.glsl",
                L"Anime4K_AutoDownscalePre_x2.glsl",
                L"Anime4K_AutoDownscalePre_x4.glsl",
                L"Anime4K_Upscale_CNN_x2_M.glsl",
            });
            break;
        default:
            break;
    }

    mpv_set_property_string(mpv_, "glsl-shaders", shaders.c_str());
}

void MpvEngine::set_zoom(double zoom) {
    if (!mpv_) return;
    double z = clamp_zoom(zoom);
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
