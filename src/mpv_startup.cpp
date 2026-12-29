#include "mpv_engine.hpp"

#include <delayimp.h>
#include <mpv/client.h>

#include <filesystem>
#include <memory>
#include <utility>

#include "app_config.hpp"
#include "win_util.hpp"
#include "startup_clock.hpp"

namespace {

// Resolve every delay import on the loader thread. A broken or mismatched
// portable installation should produce a startup error, not a delayed crash.
HRESULT bind_mpv_imports() {
    __try {
        return __HrLoadAllImportsForDll("libmpv-2.dll");
    } __except (GetExceptionCode() == VcppException(ERROR_SEVERITY_ERROR, ERROR_MOD_NOT_FOUND) ||
                GetExceptionCode() == VcppException(ERROR_SEVERITY_ERROR, ERROR_PROC_NOT_FOUND)
                    ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH) {
        return E_FAIL;
    }
}

bool load_mpv_library() {
    const std::wstring exe = current_exe_path();
    if (exe.empty()) return false;
    const auto dll = std::filesystem::path(exe).parent_path() / L"libmpv-2.dll";
    HMODULE library = LoadLibraryExW(dll.c_str(), nullptr,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) return false;
    const HRESULT result = bind_mpv_imports();
    FreeLibrary(library); // The delay loader holds its own reference.
    return SUCCEEDED(result);
}

} // namespace

void MpvEngine::begin_init(HWND hwnd, UINT ready_message) {
    // The UI can use state_ while the worker exclusively owns prepared_ and
    // the log. No UI command reaches libmpv until finish_init publishes mpv_.
    initializer_ = std::thread([this, hwnd, ready_message] {
        try {
            prepared_ = prepare(hwnd);
        } catch (...) {
            prepared_ = nullptr;
        }
        PostMessageW(hwnd, ready_message, 0, 0);
    });
}

bool MpvEngine::finish_init(std::function<bool()> on_wakeup) {
    if (!initializer_.joinable()) return false;
    initializer_.join();
    mpv_ = std::exchange(prepared_, nullptr);
    if (!mpv_) return false;
    on_wakeup_ = std::move(on_wakeup);
    observe_properties();
    mpv_set_wakeup_callback(mpv_, &MpvEngine::wakeup_trampoline, this);
    request_wakeup(); // Drain events queued before installing the callback.
    return true;
}

mpv_handle* MpvEngine::prepare(HWND video_hwnd) {
    init_log_file();
    if (!load_mpv_library()) {
        log_stream_ << "[error] Cannot load bundled libmpv-2.dll\n" << std::flush;
        return nullptr;
    }
    library_ms_ = startup_ms();
    std::unique_ptr<mpv_handle, decltype(&mpv_terminate_destroy)> handle(
        mpv_create(), &mpv_terminate_destroy);
    auto* player = handle.get();
    if (!player) {
        log_stream_ << "[error] mpv_create failed\n" << std::flush;
        return nullptr;
    }

    int64_t wid = reinterpret_cast<intptr_t>(video_hwnd);
    mpv_set_option(player, "wid", MPV_FORMAT_INT64, &wid);
    mpv_set_option_string(player, "config", "yes");
    mpv_set_option_string(player, "osc", "no");
    mpv_set_option_string(player, "osd-bar", "no");
    mpv_set_option_string(player, "input-default-bindings", "no");
    mpv_set_option_string(player, "input-vo-keyboard", "no");
    mpv_set_option_string(player, "keep-open", "yes");
    mpv_set_option_string(player, "save-position-on-quit", "no");

    const std::string wl_dir = utf16_to_utf8(AppConfig::watch_later_dir());
    mpv_set_option_string(player, "watch-later-directory", wl_dir.c_str());

    const auto cache_dir = utf16_to_utf8((std::filesystem::path(AppConfig::config_dir()) / L"stream_cache").wstring());
    mpv_set_option_string(player, "demuxer-cache-dir", cache_dir.c_str());

    const int result = mpv_initialize(player);
    if (result < 0) {
        log_stream_ << "[error] mpv_initialize: " << mpv_error_string(result) << '\n' << std::flush;
        return nullptr;
    }

    mpv_request_log_messages(player, "warn");
    engine_ms_ = startup_ms();
    // Keep per-file track selections while storing volume and speed globally.
    char* watch_options = mpv_get_property_string(player, "options/watch-later-options");
    if (watch_options) {
        std::string options(watch_options);
        mpv_free(watch_options);
        for (const auto* name : {",volume", ",speed"}) {
            const auto position = options.find(name);
            if (position != std::string::npos) options.erase(position, std::char_traits<char>::length(name));
        }
        const int watch_result = mpv_set_property_string(player, "options/watch-later-options", options.c_str());
        if (watch_result < 0) log_stream_ << "[error] watch-later options: " << mpv_error_string(watch_result) << '\n';
    }

    return handle.release();
}
