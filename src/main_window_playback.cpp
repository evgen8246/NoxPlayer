#include "main_window.hpp"

#include <algorithm>
#include <format>
#include <utility>

#include "playback_format.hpp"

void MainWindow::apply_playback_settings() {
    mpv_.set_volume(config_.volume);
    mpv_.set_speed(config_.speed);
    mpv_.set_ram_cache_mb(config_.ram_cache_mb);
    if (mpv_.set_upscaler_preset(config_.upscaler)) {
        overlay_.set_upscaler_preset(config_.upscaler);
    } else {
        overlay_.set_upscaler_preset(0);
        overlay_.show_osd(L"Не удалось применить апскейлер");
    }
}

void MainWindow::wire_callbacks() {
    mpv_.on_first_playback = [hwnd = hwnd_] {
        PostMessageW(hwnd, kMsgSystemMedia, 0, 0);
    };
    mpv_.on_stream_confirmation = [this](uint64_t id, bool playing) {
        ipc_bridge_.complete_request(id, playing);
    };
    mpv_.on_state_changed = [this]() { sync_overlay_state(); };
    mpv_.on_playback_error = [this](bool network) {
        overlay_.set_home(true);
        show_hud_temporarily();
        overlay_.show_osd(network
            ? L"Не удалось открыть видео. Проверьте ссылку и подключение."
            : L"Не удалось открыть видео.");
    };
    mpv_.on_quality_switch_failed = [this]() {
        show_hud_temporarily();
        overlay_.show_osd(L"Качество недоступно. Возврат к прежнему потоку.");
    };
    mpv_.on_eof_reached = [this]() {
        if (config_.auto_next && queue_.next()) {
            load_current_playlist_item();
            mpv_.set_pause(false);
        }
    };

    overlay_.on_recent = [this](const std::wstring& path) { open_files({path}); };
    overlay_.on_open_file = [this]() { open_file_dialog(false); };
    overlay_.on_open_url = [this](bool home_button) { open_url_dialog(home_button); };
    overlay_.on_open_settings = [this]() { open_settings_dialog(); };
    overlay_.on_toggle_play = [this]() { mpv_.toggle_pause(); };
    overlay_.on_seek_fraction = [this](double fraction, ScrubPhase phase) {
        if (scrub_throttle_.should_seek(phase)) {
            mpv_.seek_fraction(fraction, phase == ScrubPhase::Commit);
        }
    };
    thumb_gen_.set_ready_callback([hwnd = hwnd_] { PostMessageW(hwnd, kMsgThumbReady, 0, 0); });
    overlay_.on_request_thumbnail = [this](double seconds) {
        const double dur = mpv_.state().duration;
        if (dur <= 0.0) {
            overlay_.clear_preview_thumbnail();
            return;
        }
        const double clamped_sec = std::clamp(seconds, 0.0, dur);
        if (ThumbFramePtr cached = thumb_gen_.try_get_cached(clamped_sec)) {
            overlay_.set_preview_thumbnail(std::move(cached));
            return;
        }
        overlay_.clear_preview_thumbnail();
        thumb_gen_.request_thumbnail(clamped_sec);
    };

    overlay_.on_select_speed = [this](double speed) {
        mpv_.set_speed(speed);
        config_.speed = clamp_playback_speed(speed);
        overlay_.show_osd(L"Скорость: " + format_speed_chip(speed));
    };
    overlay_.on_select_audio = [this](int64_t id) { mpv_.select_audio_track(id); };
    overlay_.on_select_sub = [this](int64_t id) { mpv_.select_sub_track(id); };
    overlay_.on_add_sub_file = [this]() { open_subtitle_dialog(); };
    overlay_.on_select_quality = [this](size_t index) {
        const auto& qualities = mpv_.state().qualities;
        if (index >= qualities.size()) return;
        overlay_.show_osd(L"Качество: " + qualities[index].label);
        mpv_.select_quality(index);
    };
    overlay_.on_select_upscaler = [this](int preset) {
        const int clamped = clamp_upscaler_preset(preset);
        if (!mpv_.set_upscaler_preset(clamped)) {
            overlay_.show_osd(L"Не удалось применить апскейлер");
            return;
        }
        config_.upscaler = clamped;
        overlay_.set_upscaler_preset(clamped);
        config_.save();
        overlay_.show_osd(std::format(L"Апскейлер: {}", upscaler_preset_label(clamped)));
    };
    overlay_.on_toggle_mute = [this]() { mpv_.toggle_mute(); };
    overlay_.on_set_volume = [this](double vol) {
        if (mpv_.state().muted && vol > 0.5) mpv_.toggle_mute();
        mpv_.set_volume(vol);
        config_.volume = clamp_volume(vol);
    };
    overlay_.on_toggle_fullscreen = [this]() { toggle_fullscreen(); };
    overlay_.on_exit_pip = [this]() { exit_pip(true); };
    overlay_.on_close_pip = [this]() { minimize_from_pip(); };
    overlay_.on_minimize = [this]() {
        if (!mpv_.state().paused && enter_auto_pip()) return;
        ShowWindow(hwnd_, SW_MINIMIZE);
    };
    overlay_.on_maximize_restore = [this]() {
        if (picture_in_picture_) {
            set_picture_in_picture(false);
            return;
        }
        if (fullscreen_) {
            toggle_fullscreen();
            return;
        }
        ShowWindow(hwnd_, IsZoomed(hwnd_) ? SW_RESTORE : SW_MAXIMIZE);
    };
    overlay_.on_close = [this]() { PostMessageW(hwnd_, WM_CLOSE, 0, 0); };

    overlay_.on_select_playlist_item = [this](size_t index) {
        if (queue_.select(index)) {
            load_current_playlist_item();
        }
    };
    overlay_.on_add_playlist_files = [this]() { open_file_dialog(true); };
    overlay_.on_clear_playlist = [this]() {
        queue_.clear();
        sync_overlay_state();
    };

    overlay_.on_user_activity = [this]() { show_hud_temporarily(); };
    overlay_.on_pointer_move = [this]() { note_pointer_movement(); };
    overlay_.on_context_menu = [this](POINT pt) { show_context_menu(pt); };
}

void MainWindow::open_files(const std::vector<std::wstring>& paths, bool append) {
    queue_.open(paths, append);
}

void MainWindow::apply_import(PlaylistBatch batch) {
    const auto previous_size = queue_.model().size();
    switch (queue_.apply(std::move(batch))) {
        case PlaylistChange::EmptyInput:
            overlay_.show_osd(L"В папке нет доступных видео");
            break;
        case PlaylistChange::Unchanged:
            break;
        case PlaylistChange::Appended:
            sync_overlay_state();
            overlay_.show_osd(std::format(L"Добавлено файлов: {}", queue_.model().size() - previous_size));
            break;
        case PlaylistChange::OpenCurrent:
            load_current_playlist_item();
            break;
    }
}

void MainWindow::load_current_playlist_item() {
    const auto* item = queue_.model().current();
    if (!item) return;
    if (!initialized_) {
        update_media_title(item->title);
        return;
    }

    prepare_media(item->path);
    if (!item->remote) current_local_ = item->path;
    mpv_.load_file(*item, config_.network_disk_cache);
    update_media_title(item->title);
}

void MainWindow::open_pending_streams() {
    if (!initialized_) return;
    auto latest = ipc_bridge_.take_latest_request();
    if (!latest) return;
    if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
    SetForegroundWindow(hwnd_);
    queue_.clear();
    prepare_media(latest->url);
    mpv_.load_stream(*latest);
    mpv_.set_pause(false);
    update_media_title(mpv_.state().media_title);
    overlay_.show_osd(L"Загрузка потока…");
}

void MainWindow::prepare_media(std::wstring_view path) {
    persist_current_media();
    current_local_.clear();
    overlay_.set_home(false);
    show_hud_temporarily();
    overlay_.finish_scrubbing(true);
    overlay_.clear_preview_thumbnail();
    thumb_gen_.set_media(path);
}

void MainWindow::update_media_title(const std::wstring& title) {
    SetWindowTextW(hwnd_, (title + L" — NoxPlayer").c_str());
    sync_overlay_state();
}

void MainWindow::handle_smtc_action(SmtcAction action) {
    switch (action) {
        case SmtcAction::Play:
            mpv_.set_pause(false);
            break;
        case SmtcAction::Pause:
        case SmtcAction::Stop:
            mpv_.set_pause(true);
            break;
        case SmtcAction::Next:
            if (queue_.next()) load_current_playlist_item();
            break;
        case SmtcAction::Previous:
            if (queue_.previous()) load_current_playlist_item();
            break;
    }
}

void MainWindow::sync_overlay_state() {
    const PlaybackState& s = mpv_.state();
    apply_window_topmost();
    overlay_.update_state(fullscreen_, IsZoomed(hwnd_) != FALSE, picture_in_picture_);

    taskbar_.update(s.has_media, s.paused, s.time_pos, s.duration);
    smtc_.update_playback(s.has_media, s.paused, queue_.model().has_prev(), queue_.model().has_next());
    if (!s.media_title.empty()) {
        smtc_.update_metadata(s.media_title);
    }
    smtc_.update_timeline(s.time_pos, s.duration);

    if (const auto percent = buffering_notice_.update(s.paused_for_cache, s.cache_buffering_state)) {
        overlay_.show_osd(std::format(L"Буферизация… {}%", *percent));
    }
}
