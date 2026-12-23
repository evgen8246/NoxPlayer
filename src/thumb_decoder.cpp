#include "thumb_decoder.hpp"

#include <windows.h>
#include <mpv/client.h>
#include <mpv/render.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <string_view>

namespace {

std::string wide_to_utf8(std::wstring_view w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

struct MpvApi {
    HMODULE module = nullptr;
    mpv_handle* (*create)() = nullptr;
    void (*terminate_destroy)(mpv_handle*) = nullptr;
    int (*set_option_string)(mpv_handle*, const char*, const char*) = nullptr;
    int (*initialize)(mpv_handle*) = nullptr;
    mpv_event* (*wait_event)(mpv_handle*, double) = nullptr;
    int (*command)(mpv_handle*, const char**) = nullptr;
    int (*get_property)(mpv_handle*, const char*, mpv_format, void*) = nullptr;
    int (*render_create)(mpv_render_context**, mpv_handle*, mpv_render_param*) = nullptr;
    int (*render_render)(mpv_render_context*, mpv_render_param*) = nullptr;
    void (*render_free)(mpv_render_context*) = nullptr;

    bool load() {
        if (module) return true;
        std::wstring exe(32768, L'\0');
        const DWORD len = GetModuleFileNameW(nullptr, exe.data(), static_cast<DWORD>(exe.size()));
        if (len && len < exe.size()) {
            exe.resize(len);
            const auto dll = std::filesystem::path(exe).parent_path() / L"libmpv-2.dll";
            module = LoadLibraryExW(dll.c_str(), nullptr,
                LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        }
        if (!module) {
            module = LoadLibraryW(L"libmpv-2.dll");
        }
        if (!module) return false;

        auto bind = [this](auto& fn, const char* name) {
            fn = reinterpret_cast<std::remove_reference_t<decltype(fn)>>(GetProcAddress(module, name));
            return fn != nullptr;
        };
        if (!bind(create, "mpv_create") ||
            !bind(terminate_destroy, "mpv_terminate_destroy") ||
            !bind(set_option_string, "mpv_set_option_string") ||
            !bind(initialize, "mpv_initialize") ||
            !bind(wait_event, "mpv_wait_event") ||
            !bind(command, "mpv_command") ||
            !bind(get_property, "mpv_get_property") ||
            !bind(render_create, "mpv_render_context_create") ||
            !bind(render_render, "mpv_render_context_render") ||
            !bind(render_free, "mpv_render_context_free")) {
            FreeLibrary(module);
            module = nullptr;
            return false;
        }
        return true;
    }
};

MpvApi& mpv_api() {
    static MpvApi api;
    return api;
}

} // namespace

ThumbDecoder::~ThumbDecoder() {
    reset();
}

void ThumbDecoder::reset() {
    if (render_) {
        mpv_api().render_free(render_);
        render_ = nullptr;
    }
    if (mpv_) {
        mpv_api().terminate_destroy(mpv_);
        mpv_ = nullptr;
    }
    loaded_path_.clear();
    video_w_ = 0;
    video_h_ = 0;
}

bool ThumbDecoder::ensure_mpv() {
    if (mpv_ && render_) return true;
    reset();
    auto& api = mpv_api();
    if (!api.load()) return false;

    mpv_handle* handle = api.create();
    if (!handle) return false;

    api.set_option_string(handle, "config", "no");
    api.set_option_string(handle, "vo", "libmpv");
    api.set_option_string(handle, "ao", "null");
    api.set_option_string(handle, "vid", "auto");
    api.set_option_string(handle, "aid", "no");
    api.set_option_string(handle, "sid", "no");
    api.set_option_string(handle, "hwdec", "no");
    api.set_option_string(handle, "osc", "no");
    api.set_option_string(handle, "osd-bar", "no");
    api.set_option_string(handle, "input-default-bindings", "no");
    api.set_option_string(handle, "input-vo-keyboard", "no");
    api.set_option_string(handle, "hr-seek", "no");
    api.set_option_string(handle, "pause", "yes");
    api.set_option_string(handle, "keep-open", "yes");

    if (api.initialize(handle) < 0) {
        api.terminate_destroy(handle);
        return false;
    }

    char api_type[] = MPV_RENDER_API_TYPE_SW;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, api_type},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpv_render_context* ctx = nullptr;
    if (api.render_create(&ctx, handle, params) < 0 || !ctx) {
        api.terminate_destroy(handle);
        return false;
    }

    mpv_ = handle;
    render_ = ctx;
    return true;
}

bool ThumbDecoder::load_media(const std::wstring& media_path, const std::atomic_bool& stop) {
    if (loaded_path_ == media_path && video_w_ > 0 && video_h_ > 0) return true;
    auto& api = mpv_api();
    loaded_path_.clear();
    video_w_ = 0;
    video_h_ = 0;

    const std::string utf8 = wide_to_utf8(media_path);
    const char* cmd[] = {"loadfile", utf8.c_str(), "replace", nullptr};
    if (api.command(mpv_, cmd) < 0) return false;

    const ULONGLONG start = GetTickCount64();
    constexpr ULONGLONG kLoadTimeoutMs = 4000;
    bool loaded = false;
    while (!stop.load(std::memory_order_acquire) && GetTickCount64() - start < kLoadTimeoutMs) {
        mpv_event* ev = api.wait_event(mpv_, 0.05);
        if (!ev || ev->event_id == MPV_EVENT_NONE) continue;
        if (ev->event_id == MPV_EVENT_FILE_LOADED) {
            loaded = true;
            loaded_path_ = media_path;
        }
        if (ev->event_id == MPV_EVENT_VIDEO_RECONFIG || ev->event_id == MPV_EVENT_PLAYBACK_RESTART) {
            int64_t dw = 0, dh = 0;
            if (api.get_property(mpv_, "dwidth", MPV_FORMAT_INT64, &dw) >= 0 &&
                api.get_property(mpv_, "dheight", MPV_FORMAT_INT64, &dh) >= 0 &&
                dw > 0 && dh > 0) {
                video_w_ = static_cast<int>(dw);
                video_h_ = static_cast<int>(dh);
                if (loaded) return true;
            }
        }
        if (ev->event_id == MPV_EVENT_END_FILE) {
            const auto* end = static_cast<const mpv_event_end_file*>(ev->data);
            if (end && end->reason == MPV_END_FILE_REASON_ERROR) return false;
        }
    }
    if (loaded) {
        int64_t dw = 0, dh = 0;
        if (api.get_property(mpv_, "dwidth", MPV_FORMAT_INT64, &dw) >= 0 &&
            api.get_property(mpv_, "dheight", MPV_FORMAT_INT64, &dh) >= 0 &&
            dw > 0 && dh > 0) {
            video_w_ = static_cast<int>(dw);
            video_h_ = static_cast<int>(dh);
            return true;
        }
    }
    return false;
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

    auto& api = mpv_api();
    const std::string sec_str = std::format("{:.2f}", std::max(0.0, seconds));
    const char* seek_cmd[] = {"seek", sec_str.c_str(), "absolute+keyframes", nullptr};
    if (api.command(mpv_, seek_cmd) < 0) return std::nullopt;

    const ULONGLONG start = GetTickCount64();
    constexpr ULONGLONG kSeekTimeoutMs = 2000;
    while (!stop.load(std::memory_order_acquire) && GetTickCount64() - start < kSeekTimeoutMs) {
        mpv_event* ev = api.wait_event(mpv_, 0.02);
        if (!ev || ev->event_id == MPV_EVENT_NONE) continue;
        if (ev->event_id == MPV_EVENT_PLAYBACK_RESTART) break;
        if (ev->event_id == MPV_EVENT_END_FILE) return std::nullopt;
    }
    if (stop.load(std::memory_order_acquire)) return std::nullopt;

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
    if (api.render_render(render_, params) < 0) return std::nullopt;

    for (size_t i = 3; i < out.bgra.size(); i += 4) {
        out.bgra[i] = 0xFF;
    }
    return out;
}
