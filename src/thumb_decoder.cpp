#include "thumb_decoder.hpp"

#include <windows.h>
#include <mpv/client.h>
#include <mpv/render.h>

#include <algorithm>
#include <cmath>
#include <format>

#include "win_util.hpp"

ThumbDecoder::~ThumbDecoder() {
    reset();
}

void ThumbDecoder::reset() {
    if (render_) {
        mpv_render_context_free(render_);
        render_ = nullptr;
    }
    if (mpv_) {
        mpv_terminate_destroy(mpv_);
        mpv_ = nullptr;
    }
    loaded_path_.clear();
    video_w_ = 0;
    video_h_ = 0;
}

bool ThumbDecoder::ensure_mpv() {
    if (mpv_ && render_) return true;
    reset();

    mpv_handle* handle = mpv_create();
    if (!handle) return false;

    mpv_set_option_string(handle, "config", "no");
    mpv_set_option_string(handle, "vo", "libmpv");
    mpv_set_option_string(handle, "ao", "null");
    mpv_set_option_string(handle, "vid", "auto");
    mpv_set_option_string(handle, "aid", "no");
    mpv_set_option_string(handle, "sid", "no");
    mpv_set_option_string(handle, "hwdec", "no");
    mpv_set_option_string(handle, "osc", "no");
    mpv_set_option_string(handle, "osd-bar", "no");
    mpv_set_option_string(handle, "input-default-bindings", "no");
    mpv_set_option_string(handle, "input-vo-keyboard", "no");
    mpv_set_option_string(handle, "hr-seek", "yes");
    mpv_set_option_string(handle, "pause", "yes");
    mpv_set_option_string(handle, "keep-open", "yes");

    if (mpv_initialize(handle) < 0) {
        mpv_terminate_destroy(handle);
        return false;
    }

    char api_type[] = MPV_RENDER_API_TYPE_SW;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, api_type},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpv_render_context* ctx = nullptr;
    if (mpv_render_context_create(&ctx, handle, params) < 0 || !ctx) {
        mpv_terminate_destroy(handle);
        return false;
    }

    mpv_ = handle;
    render_ = ctx;
    return true;
}

bool ThumbDecoder::load_media(const std::wstring& media_path, const std::atomic_bool& stop) {
    if (loaded_path_ == media_path && video_w_ > 0 && video_h_ > 0) return true;
    loaded_path_.clear();
    video_w_ = 0;
    video_h_ = 0;

    const std::string utf8 = utf16_to_utf8(media_path);
    const char* cmd[] = {"loadfile", utf8.c_str(), "replace", nullptr};
    if (mpv_command(mpv_, cmd) < 0) return false;

    const ULONGLONG start = GetTickCount64();
    constexpr ULONGLONG kLoadTimeoutMs = 4000;
    bool loaded = false;
    while (!stop.load(std::memory_order_acquire) && GetTickCount64() - start < kLoadTimeoutMs) {
        mpv_event* ev = mpv_wait_event(mpv_, 0.05);
        if (!ev || ev->event_id == MPV_EVENT_NONE) continue;
        if (ev->event_id == MPV_EVENT_FILE_LOADED) loaded = true;
        if (ev->event_id == MPV_EVENT_PLAYBACK_RESTART && loaded && read_video_size()) {
            loaded_path_ = media_path;
            return true;
        }
        if (ev->event_id == MPV_EVENT_END_FILE) {
            const auto* end = static_cast<const mpv_event_end_file*>(ev->data);
            // Replacing a file also emits END_FILE for the previous one.
            if (loaded || (end && end->reason == MPV_END_FILE_REASON_ERROR)) break;
        }
    }
    reset();
    return false;
}

bool ThumbDecoder::read_video_size() {
    int64_t width = 0, height = 0;
    if (mpv_get_property(mpv_, "dwidth", MPV_FORMAT_INT64, &width) < 0 ||
        mpv_get_property(mpv_, "dheight", MPV_FORMAT_INT64, &height) < 0 ||
        width <= 0 || height <= 0) return false;
    video_w_ = static_cast<int>(width);
    video_h_ = static_cast<int>(height);
    return true;
}

std::optional<ThumbFrame> ThumbDecoder::decode(
    const std::wstring& media_path,
    double seconds,
    int64_t bucket_sec,
    const std::atomic_bool& stop) {
    if (stop.load(std::memory_order_acquire) || media_path.empty()) return std::nullopt;
    if (!ensure_mpv()) return std::nullopt;
    if (!load_media(media_path, stop)) return std::nullopt;
    if (stop.load(std::memory_order_acquire)) return std::nullopt;

    const std::string sec_str = std::format("{:.2f}", std::max(0.0, seconds));
    const char* seek_cmd[] = {"seek", sec_str.c_str(), "absolute+exact", nullptr};
    if (mpv_command(mpv_, seek_cmd) < 0) return std::nullopt;

    const ULONGLONG start = GetTickCount64();
    constexpr ULONGLONG kSeekTimeoutMs = 2000;
    bool seeking = false;
    bool ready = false;
    while (!stop.load(std::memory_order_acquire) && GetTickCount64() - start < kSeekTimeoutMs) {
        mpv_event* ev = mpv_wait_event(mpv_, 0.02);
        if (!ev || ev->event_id == MPV_EVENT_NONE) continue;
        if (ev->event_id == MPV_EVENT_SEEK) seeking = true;
        if (ev->event_id == MPV_EVENT_PLAYBACK_RESTART && seeking) {
            ready = true;
            break;
        }
        if (ev->event_id == MPV_EVENT_END_FILE) break;
    }
    if (!ready || stop.load(std::memory_order_acquire)) {
        reset();
        return std::nullopt;
    }

    constexpr int kTargetW = 240;
    const int dst_w = kTargetW;
    const int dst_h = std::clamp(
        static_cast<int>(std::lround(video_h_ * (static_cast<double>(kTargetW) / video_w_))),
        1, 1024);

    ThumbFrame out;
    out.width = dst_w;
    out.height = dst_h;
    out.bucket_sec = bucket_sec;
    out.bgra.resize(static_cast<size_t>(dst_w) * dst_h * 4);

    int size[2] = {dst_w, dst_h};
    char format[] = "bgr0";
    size_t stride = static_cast<size_t>(dst_w) * 4;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_SW_SIZE, size},
        {MPV_RENDER_PARAM_SW_FORMAT, format},
        {MPV_RENDER_PARAM_SW_STRIDE, &stride},
        {MPV_RENDER_PARAM_SW_POINTER, out.bgra.data()},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    if (mpv_render_context_render(render_, params) < 0) return std::nullopt;

    for (size_t i = 3; i < out.bgra.size(); i += 4) {
        out.bgra[i] = 0xFF;
    }
    return out;
}
