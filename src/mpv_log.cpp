#include "mpv_engine.hpp"

#include <mpv/client.h>

#include <filesystem>
#include <format>

#include "app_config.hpp"
#include "log_redaction.hpp"
#include "startup_clock.hpp"

namespace fs = std::filesystem;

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
        level, redact_log_urls(prefix), redact_log_urls(text)
    );
    if (msg->log_level <= MPV_LOG_LEVEL_ERROR) {
        log_stream_.flush();
    }
}

void MpvEngine::log_startup(const StartupTimings& times) {
    log_stream_ << "[startup] entry_ms=" << times.entry << " settings_ms=" << times.settings
                << " class_ms=" << times.registration << " owner_ms=" << times.owner
                << " frame_ms=" << times.frame << " overlay_ms=" << times.overlay
                << " workers_ms=" << times.workers << " shown_ms=" << times.shown
                << " window_ms=" << times.window << " library_ms=" << library_ms_
                << " engine_ms=" << engine_ms_ << " hud_ms=" << times.hud << '\n' << std::flush;
}
