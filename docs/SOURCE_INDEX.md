# Указатель исходников и проверок

Срез [17c3216](https://github.com/evgen8246/NoxPlayer/tree/17c3216). Пути ведут в текущую копию. Поиск по имени файла показывает объявления и прямые локальные включения. Список символов извлечён из однострочных сигнатур и может пропускать шаблоны, методы внутри классов и многострочные объявления. Для точного поиска используйте `rg -n -F "имя" src tests browser_extension scripts`.

## Graphify

Из корня выполните `graphify extract ./src --code-only`. При проверке Graphify 0.9.133 обработал 105 файлов C++, получил 1 987 узлов, 4 038 связей и 91 сообщество. Локальный результат находится в `src/graphify-out/graph.json`. Сверяйте поле `built_at_commit` с историей изменений `git log -1 -- src`. После изменения файлов в src повторите извлечение. В 1.6.22 исходники в `src/` совпадают с 1.6.20. Изменения Bridge проверяйте в `browser_extension/` и `tests/extension_background.test.js`. В репозитории хранится этот указатель, граф создаётся локально.

Граф неориентированный. Связи с меткой INFERRED требуют проверки определения и места вызова. Парсер сообщил об ошибке разбора [playlist_import.hpp](../src/playlist_import.hpp) и шести файлах без извлечённых символов. В заголовке объявлены `resolve_inputs` и `prepare_import`, реализации в [playlist_import.cpp](../src/playlist_import.cpp). Для переходов через сообщения Win32, Native Messaging и события libmpv сверяйте обе стороны по [карте архитектуры](../ARCHITECTURE.md). Скрипты, расширение и тесты добавлены в таблицу по Git отдельно от графа.

## Файлы

Файл | Символы для поиска | Локальные включения
--- | --- | ---
[.github/workflows/windows.yml](../.github/workflows/windows.yml) | — | —
[browser_extension/background.js](../browser_extension/background.js) — Запросы, документы, потоки и подтверждение запуска | `storageKey`, `getStreams`, `saveStreams`, `clearStreams`, `extractHeaders`, `tabState`, `beginNavigation`, `rememberRequestHeaders`, `takePendingRequest`, `queued`, `urlPath`, `isSegmentUrl`, `isHttpUrl`, `isStreamUrl`, `responseContentType`, `detectQualityTag`, `trimStreams`, `updateBadge`, `currentDocument`, `recordStream`, `clearFrameStreams`, `pauseVideo`, `sendNativeStream`, `variantKey`, `qualityVariants` | —
[browser_extension/install-chrome.ps1](../browser_extension/install-chrome.ps1) | — | —
[browser_extension/install.bat](../browser_extension/install.bat) | — | —
[browser_extension/install.ps1](../browser_extension/install.ps1) | — | —
[browser_extension/manifest.json](../browser_extension/manifest.json) — Разрешения расширения, включая webNavigation и nativeMessaging | — | —
[browser_extension/popup.html](../browser_extension/popup.html) — Прокручиваемый список источников и статус передачи | — | —
[browser_extension/popup.js](../browser_extension/popup.js) | `setStatus`, `sendMessage`, `renderEmpty`, `renderStreams`, `init` | —
[browser_extension/stream-label.js](../browser_extension/stream-label.js) — Название, серия, формат, домен и разрешение | `episodeInText`, `episodeInUrl`, `shortPageTitle`, `streamLabel` | —
[design/editor/app.js](../design/editor/app.js) | `normalize`, `buildReleaseState`, `save`, `fit`, `syncHudPartFromMaster`, `apply`, `addSelectControl`, `drawControls`, `positionUrl`, `show`, `selectView`, `stopSimulatedPlayback`, `showScene`, `openMedia`, `showTime`, `showMenu`, `playing`, `updateSelectionOutline`, `ResizeObserver` | —
[design/editor/index.html](../design/editor/index.html) | — | —
[design/editor/style.css](../design/editor/style.css) | — | —
[design/editor/theme.js](../design/editor/theme.js) | — | —
[resources/NoxPlayer.rc](../resources/NoxPlayer.rc) | — | resource.h, version.h
[resources/resource.h](../resources/resource.h) | — | —
[scripts/measure-startup.ps1](../scripts/measure-startup.ps1) — Замеры отклика окна и начала воспроизведения | `Measure-PlayerLaunch`, `Get-Median` | —
[scripts/package-chrome-extension.ps1](../scripts/package-chrome-extension.ps1) — ZIP для магазина | — | —
[scripts/setup-libmpv.ps1](../scripts/setup-libmpv.ps1) — Загрузка проверенных по SHA-256 libmpv (и FFmpeg только для CI-тестов), генерация mpv.lib | `Expand-VerifiedSdk` | —
[scripts/setup-vulkan-loader.ps1](../scripts/setup-vulkan-loader.ps1) — Сборка Vulkan Loader из исходников | `Get-Source` | —
[scripts/test-installed-bridge.cjs](../scripts/test-installed-bridge.cjs) — Проверка установленного моста в браузере | `run` | —
[scripts/test-installer.ps1](../scripts/test-installer.ps1) — Установка, удаление и обновление с 1.1.0, 1.6.14 и 1.6.19 | `Install-Package` | —
[scripts/test-windows.ps1](../scripts/test-windows.ps1) — E2E-проверки на PowerShell 7 (плейлист, скраб, миниатюры, HTTP/HTTPS URL) | `Handler`, `ThreadingHTTPServer` | —
[scripts/update-player.ps1](../scripts/update-player.ps1) — Проверка версии, загрузка и проверка установщика | `Send-UpdateProgress`, `Save-Installer`, `Get-LongPath`, `Send-UpdateStatus` | —
[shaders/Anime4K_AutoDownscalePre_x2.glsl](../shaders/Anime4K_AutoDownscalePre_x2.glsl) | `hook` | —
[shaders/Anime4K_AutoDownscalePre_x4.glsl](../shaders/Anime4K_AutoDownscalePre_x4.glsl) | `hook` | —
[shaders/Anime4K_Clamp_Highlights.glsl](../shaders/Anime4K_Clamp_Highlights.glsl) | `get_luma`, `hook` | —
[shaders/Anime4K_Restore_CNN_M.glsl](../shaders/Anime4K_Restore_CNN_M.glsl) | `hook` | —
[shaders/Anime4K_Restore_CNN_VL.glsl](../shaders/Anime4K_Restore_CNN_VL.glsl) | `hook` | —
[shaders/Anime4K_Upscale_CNN_x2_M.glsl](../shaders/Anime4K_Upscale_CNN_x2_M.glsl) | `hook` | —
[shaders/Anime4K_Upscale_CNN_x2_VL.glsl](../shaders/Anime4K_Upscale_CNN_x2_VL.glsl) | `hook` | —
[src/app_config.cpp](../src/app_config.cpp) | `resolve_config_dir`, `AppConfig::config_dir`, `AppConfig::config_file_path`, `AppConfig::watch_later_dir`, `AppConfig::load`, `AppConfig::save` | app_config.hpp, win_util.hpp
[src/app_config.hpp](../src/app_config.hpp) | `AppConfig` | player_settings.hpp
[src/backdrop_capture.cpp](../src/backdrop_capture.cpp) | `close`, `software_adapter`, `BackdropCapture::start`, `BackdropCapture::stop`, `BackdropCapture::reset`, `BackdropCapture::update`, `BackdropCapture::client_offset` | backdrop_capture.hpp
[src/backdrop_capture.hpp](../src/backdrop_capture.hpp) | `BackdropCapture` | —
[src/browser_registration.cpp](../src/browser_registration.cpp) — Регистрация Native Messaging для текущего пользователя | `set_hkcu_default_string`, `is_browser_extension_id`, `register_browser_host` | browser_registration.hpp, app_config.hpp, json_text.hpp, win_util.hpp
[src/browser_registration.hpp](../src/browser_registration.hpp) | `is_browser_extension_id`, `register_browser_host` | —
[src/design_theme.hpp](../src/design_theme.hpp) — Константы цветов, прозрачности и геометрии темы (по theme.js) | `Sheen`, `Glass` | —
[src/hls_loader.cpp](../src/hls_loader.cpp) — Загрузка плейлиста HLS | `fetch_manifest`, `HlsLoader::request`, `HlsLoader::cancel`, `HlsLoader::stop`, `HlsLoader::take_result`, `HlsLoader::run` | hls_loader.hpp
[src/hls_loader.hpp](../src/hls_loader.hpp) | `HlsLoader`, `parse_hls_variants`, `is_hls_url` | media_request.hpp
[src/hls_manifest.cpp](../src/hls_manifest.cpp) — Разбор вариантов HLS | `number`, `attribute`, `is_hls_url`, `parse_hls_variants` | hls_loader.hpp
[src/home_frame_loader.cpp](../src/home_frame_loader.cpp) — Фоновая загрузка кадров истории | `HomeFrameLoader::request`, `HomeFrameLoader::cancel`, `HomeFrameLoader::shutdown`, `HomeFrameLoader::take_ready`, `HomeFrameLoader::run` | home_frame_loader.hpp, thumb_decoder.hpp, thumbnail_request.hpp
[src/home_frame_loader.hpp](../src/home_frame_loader.hpp) | `HomeFrameLoader` | recent.hpp, thumb_cache.hpp
[src/http_media_url.cpp](../src/http_media_url.cpp) | `ascii_lower`, `same_ascii_case`, `valid_port`, `valid_authority`, `media::parse_http_media_url`, `media::url_display_title`, `media::has_http_scheme` | http_media_url.hpp
[src/http_media_url.hpp](../src/http_media_url.hpp) | `HttpMediaUrl`, `parse_http_media_url`, `url_display_title`, `has_http_scheme` | —
[src/hud_animation.hpp](../src/hud_animation.hpp) | `HudAnimation` | —
[src/hud_layout.cpp](../src/hud_layout.cpp) | `place_volume_popover`, `mini_window_layout`, `player_layout`, `compute_hud_layout`, `compute_home_layout`, `contains`, `top_button_at`, `playback_button_at`, `home_target_at`, `compute_playlist_layout`, `PlaylistLayout::target_at`, `PopupTransform::map` | hud_layout.hpp, design_theme.hpp
[src/hud_layout.hpp](../src/hud_layout.hpp) | `UiRect`, `HudInput`, `HudLayout`, `HomeCardLayout`, `HomeLayout`, `HudButton`, `HudTarget`, `PlaylistLayout`, `PopupTransform`, `compute_hud_layout`, `compute_home_layout`, `top_button_at`, `playback_button_at`, `home_target_at`, `compute_playlist_layout` | playlist_viewport.hpp
[src/ipc_bridge.cpp](../src/ipc_bridge.cpp) — Связь с плеером в Windows | `read_exact`, `write_exact`, `read_message`, `write_message`, `wants_confirmation`, `finish_io`, `transfer`, `write_pipe_frame`, `read_pipe_frame`, `IpcBridge::run_native_host_mode`, `IpcBridge::send_json_to_pipe`, `IpcBridge::start_server`, `IpcBridge::request_stop`, `IpcBridge::stop_server`, `IpcBridge::take_latest_request`, `IpcBridge::take_cancelled_requests`, `IpcBridge::complete_request`, `IpcBridge::serve_client`, `IpcBridge::server_loop` | ipc_bridge.hpp, json_text.hpp, win_util.hpp
[src/ipc_bridge.hpp](../src/ipc_bridge.hpp) | `IpcBridge` | media_request.hpp
[src/json_text.cpp](../src/json_text.cpp) | `append_utf8_codepoint`, `parse_hex4`, `skip_space`, `find_string_value`, `append_unicode_escape`, `escape`, `string_field` | json_text.hpp
[src/json_text.hpp](../src/json_text.hpp) | `escape`, `string_field` | —
[src/launch_inputs.cpp](../src/launch_inputs.cpp) | `launch::absolute_input`, `launch::encode`, `launch::decode` | launch_inputs.hpp, http_media_url.hpp
[src/launch_inputs.hpp](../src/launch_inputs.hpp) | `absolute_input`, `encode`, `decode` | —
[src/log_redaction.cpp](../src/log_redaction.cpp) — Очистка адресов для журнала | `url_scheme_length`, `url_end`, `redact_log_urls` | log_redaction.hpp
[src/log_redaction.hpp](../src/log_redaction.hpp) | `redact_log_urls` | —
[src/main.cpp](../src/main.cpp) — wWinMain: CLI-флаги --native-host, --register-browser ID и --register-chrome-store ID | `wWinMain` | app_config.hpp, browser_registration.hpp, ipc_bridge.hpp, main_window.hpp, single_instance.hpp, startup_clock.hpp
[src/main_window.cpp](../src/main_window.cpp) | `MainWindow::create`, `MainWindow::restore_window_position`, `MainWindow::open_launch_inputs`, `MainWindow::finish_engine_startup`, `MainWindow::shutdown`, `MainWindow::run_message_loop`, `MainWindow::ensure_cursor_visible`, `MainWindow::note_pointer_movement`, `MainWindow::show_hud_temporarily`, `MainWindow::hide_hud_and_cursor`, `MainWindow::capture_normal_window_rect`, `MainWindow::handle_drop`, `MainWindow::wnd_proc`, `MainWindow::handle_message` | main_window.hpp, startup_clock.hpp, window_appearance.hpp, window_geometry.hpp, playback_options.hpp, ../resources/resource.h
[src/main_window.hpp](../src/main_window.hpp) | `MainWindow` | app_config.hpp, ipc_bridge.hpp, mpv_engine.hpp, playback_queue.hpp, overlay_window.hpp, playback_events.hpp, smtc_controller.hpp, playback_controller.hpp, window_modes.hpp, single_instance.hpp, taskbar_progress.hpp, startup_clock.hpp, thumb_cache.hpp, thumb_generator.hpp, window_appearance.hpp
[src/main_window_commands.cpp](../src/main_window_commands.cpp) — Контекстное меню ПКМ, диалоги файлов/субтитров, зум, громкость | `video_file_filter`, `MainWindow::handle_key_down`, `MainWindow::handle_mouse_wheel`, `MainWindow::show_context_menu`, `MainWindow::run_menu_command`, `MainWindow::open_file_dialog`, `MainWindow::open_subtitle_dialog`, `MainWindow::open_mpv_log` | main_window.hpp, media_inputs.hpp, playback_format.hpp
[src/main_window_layout.cpp](../src/main_window_layout.cpp) — Геометрия окна, fullscreen, расчёт перекрытия Z-order и мини-окно (PiP) | `visible_window_rect`, `window_occluded_fraction`, `MainWindow::set_auto_pip_timer`, `MainWindow::can_enter_auto_pip`, `MainWindow::apply_window_topmost`, `MainWindow::enter_auto_pip`, `MainWindow::exit_pip`, `MainWindow::minimize_from_pip`, `MainWindow::set_always_on_top`, `MainWindow::check_pip_window`, `MainWindow::update_auto_pip_on_activate`, `MainWindow::toggle_always_on_top`, `MainWindow::enter_pip`, `MainWindow::set_picture_in_picture`, `MainWindow::toggle_fullscreen` | main_window.hpp, window_appearance.hpp
[src/main_window_playback.cpp](../src/main_window_playback.cpp) — Смена медиа, SMTC, taskbar и автопереход | `MainWindow::apply_playback_settings`, `MainWindow::wire_callbacks`, `MainWindow::open_files`, `MainWindow::apply_import`, `MainWindow::open_pending_streams`, `MainWindow::prepare_media`, `MainWindow::update_media_title`, `MainWindow::sync_overlay_state` | main_window.hpp, playback_format.hpp
[src/main_window_settings.cpp](../src/main_window_settings.cpp) — Диалог настроек (IDD_SETTINGS), живое применение лимитов ОЗУ-кэша | `update_text`, `show_update_choice`, `update_progress`, `check_for_updates`, `settings_dialog_proc`, `MainWindow::open_settings_dialog` | main_window.hpp, window_appearance.hpp, playback_format.hpp, update_helper.hpp, ../resources/resource.h
[src/main_window_url.cpp](../src/main_window_url.cpp) — Диалог открытия прямой HTTP/HTTPS-ссылки (IDD_OPEN_URL) | `url_dialog_proc`, `MainWindow::open_url_dialog` | main_window.hpp, window_appearance.hpp, http_media_url.hpp, ../resources/resource.h
[src/media_import.cpp](../src/media_import.cpp) | `ImportWorker::start`, `ImportWorker::submit`, `ImportWorker::take_ready`, `ImportWorker::reset_locked`, `ImportWorker::cancel`, `ImportWorker::shutdown`, `ImportWorker::run` | media_import.hpp
[src/media_import.hpp](../src/media_import.hpp) | `ImportWorker` | playlist_import.hpp
[src/media_inputs.cpp](../src/media_inputs.cpp) | `media::dialog_selection`, `video`, `natural_less`, `media::expand` | media_inputs.hpp
[src/media_inputs.hpp](../src/media_inputs.hpp) | `dialog_selection`, `expand` | —
[src/media_request.cpp](../src/media_request.cpp) — Проверка входных данных Bridge | `parse_media_request` | media_request.hpp, http_media_url.hpp, json_text.hpp
[src/media_request.hpp](../src/media_request.hpp) | `MediaOpenRequest`, `parse_media_request` | quality.hpp
[src/mpv_commands.cpp](../src/mpv_commands.cpp) — Команды воспроизведения, перемотка и кэш | `MpvEngine::submit_command`, `MpvEngine::submit_property`, `MpvEngine::log_async_error`, `MpvEngine::toggle_pause`, `MpvEngine::set_pause`, `MpvEngine::seek_relative`, `MpvEngine::seek_absolute`, `MpvEngine::seek_fraction`, `MpvEngine::step_chapter`, `MpvEngine::set_volume`, `MpvEngine::toggle_mute`, `MpvEngine::set_speed`, `MpvEngine::apply_global_audio_settings`, `MpvEngine::set_ram_cache_mb`, `MpvEngine::set_upscaler_preset`, `MpvEngine::set_zoom`, `MpvEngine::adjust_zoom`, `MpvEngine::select_audio_track`, `MpvEngine::select_sub_track`, `MpvEngine::add_external_sub`, `MpvEngine::delete_watch_later`, `MpvEngine::write_watch_later` | mpv_engine.hpp, playback_options.hpp, win_util.hpp, upscaler_shaders.hpp
[src/mpv_engine.cpp](../src/mpv_engine.cpp) | `clear_stream_properties`, `MpvEngine::wakeup_trampoline`, `MpvEngine::request_wakeup`, `MpvEngine::observe_properties`, `MpvEngine::finish_stream_confirmation`, `MpvEngine::shutdown`, `MpvEngine::process_events`, `MpvEngine::clear_media_state`, `MpvEngine::apply_property`, `MpvEngine::load_file`, `MpvEngine::cancel_stream`, `MpvEngine::load_stream`, `MpvEngine::load_hls_variants`, `MpvEngine::start_stream`, `MpvEngine::restore_quality`, `MpvEngine::select_quality` | mpv_engine.hpp, media_request.hpp, win_util.hpp, playback_options.hpp, playlist_model.hpp, startup_clock.hpp
[src/mpv_engine.hpp](../src/mpv_engine.hpp) | `mpv_handle`, `mpv_event_log_message`, `mpv_event_property`, `mpv_node`, `PlaylistItem`, `StartupTimings`, `MpvEngine` | media_request.hpp, hls_loader.hpp, playback_state.hpp, playback_events.hpp
[src/mpv_log.cpp](../src/mpv_log.cpp) — Журнал libmpv | `MpvEngine::init_log_file`, `MpvEngine::close_log_file`, `MpvEngine::handle_log_message`, `MpvEngine::log_startup` | mpv_engine.hpp, app_config.hpp, log_redaction.hpp, startup_clock.hpp
[src/mpv_metadata.cpp](../src/mpv_metadata.cpp) — Чтение дорожек, глав и состояния кэша | `field`, `text_field`, `channel_label`, `MpvEngine::refresh_tracks`, `MpvEngine::refresh_chapters`, `MpvEngine::update_cache_ranges`, `MpvEngine::log_disk_cache` | mpv_engine.hpp, win_util.hpp
[src/mpv_startup.cpp](../src/mpv_startup.cpp) — Фоновая загрузка DLL и инициализация libmpv | `bind_mpv_imports`, `load_mpv_library`, `MpvEngine::begin_init`, `MpvEngine::finish_init`, `MpvEngine::prepare` | mpv_engine.hpp, app_config.hpp, win_util.hpp, startup_clock.hpp
[src/overlay_draw.cpp](../src/overlay_draw.cpp) — Геометрия HUD, компактная верхняя панель, мини-окно, ползунок громкости, тултипы, OSD | `OverlayWindow::layout_hud`, `OverlayWindow::draw_volume_popover`, `OverlayWindow::draw_button_hover`, `OverlayWindow::draw_top_bar`, `OverlayWindow::draw_play_capsule`, `OverlayWindow::draw_scrubber_capsule`, `OverlayWindow::draw_controls_capsule`, `OverlayWindow::chapter_title_at`, `OverlayWindow::draw_timeline_tooltip`, `OverlayWindow::draw_button_tooltip`, `OverlayWindow::draw_osd`, `OverlayWindow::render`, `OverlayWindow::render_frame` | overlay_window.hpp, playback_format.hpp
[src/overlay_frame.hpp](../src/overlay_frame.hpp) | `OverlayFrame` | —
[src/overlay_glass.cpp](../src/overlay_glass.cpp) — Стекло темы: размытие фона, тени, блик, фон диалогов | `empty`, `tone_matrix`, `OverlayWindow::ensure_glass_resources`, `OverlayWindow::update_backdrop`, `OverlayWindow::stop_backdrop`, `OverlayWindow::collect_backdrop`, `OverlayWindow::fill_backdrop`, `OverlayWindow::draw_shadow`, `OverlayWindow::draw_glass_shadow`, `OverlayWindow::draw_glass_tint`, `OverlayWindow::draw_themed_glass`, `OverlayWindow::hud_glass`, `OverlayWindow::dialog_rect`, `OverlayWindow::set_dialog`, `OverlayWindow::copy_dialog_backdrop` | overlay_window.hpp
[src/overlay_graphics.cpp](../src/overlay_graphics.cpp) — D3D11, DXGI, D2D1.1, DirectComposition, кэш кистей | `create_overlay_device`, `decode_home_logo`, `OverlayWindow::begin_graphics`, `OverlayWindow::release_glass_brushes`, `OverlayWindow::release_window_bitmaps`, `OverlayWindow::release_device_resources`, `OverlayWindow::load_home_logo`, `OverlayWindow::ensure_device_resources`, `OverlayWindow::create_device_resources`, `OverlayWindow::attach_back_buffer`, `OverlayWindow::resize_swap_chain`, `OverlayWindow::ensure_glass_brushes` | overlay_window.hpp, resource.h
[src/overlay_home.cpp](../src/overlay_home.cpp) — Стартовая страница, карточки недавних видео и зона перетаскивания | `OverlayWindow::enable_home_frames`, `OverlayWindow::request_home_frames`, `OverlayWindow::draw_home` | overlay_window.hpp
[src/overlay_input.cpp](../src/overlay_input.cpp) — Ввод мыши, скраббинг, ресайз за 8 краёв/углов окна | `to_dip`, `resize_cursor`, `OverlayWindow::client_dip`, `OverlayWindow::request_thumbnail_at`, `OverlayWindow::drag_owner`, `OverlayWindow::activate_popup_row`, `OverlayWindow::hit_test_resize_border`, `OverlayWindow::hover_target`, `OverlayWindow::wnd_proc`, `OverlayWindow::handle_message`, `OverlayWindow::on_timer`, `OverlayWindow::on_mouse_move`, `OverlayWindow::on_mouse_leave`, `OverlayWindow::set_resize_cursor`, `OverlayWindow::on_double_click`, `OverlayWindow::on_button_down`, `OverlayWindow::schedule_video_click`, `OverlayWindow::click_playlist`, `OverlayWindow::click_popup`, `OverlayWindow::click_volume_popover`, `OverlayWindow::click_top_bar_button`, `OverlayWindow::click_home`, `OverlayWindow::click_controls`, `OverlayWindow::begin_scrubbing`, `OverlayWindow::on_button_up`, `OverlayWindow::dismiss_volume`, `OverlayWindow::on_capture_lost`, `OverlayWindow::scroll_under_cursor` | overlay_window.hpp
[src/overlay_menus.cpp](../src/overlay_menus.cpp) — Всплывающие меню (скорость, аудио/субтитры с обрезкой/скроллом) и панель плейлиста | `OverlayWindow::draw_popup_menus`, `OverlayWindow::draw_playlist_drawer` | overlay_window.hpp, playback_format.hpp
[src/overlay_window.cpp](../src/overlay_window.cpp) | `OverlayWindow::create`, `OverlayWindow::ensure_factories`, `OverlayWindow::finish_graphics`, `OverlayWindow::destroy`, `OverlayWindow::sync_bounds_to_owner`, `OverlayWindow::set_dpi`, `OverlayWindow::apply_dpi`, `OverlayWindow::update_state`, `OverlayWindow::set_hud_visible`, `OverlayWindow::set_home`, `OverlayWindow::set_playlist_open`, `OverlayWindow::toggle_playlist`, `OverlayWindow::is_cursor_over_controls`, `OverlayWindow::show_osd`, `OverlayWindow::clear_preview_thumbnail`, `OverlayWindow::invalidate_visual_cache`, `OverlayWindow::finish_scrubbing`, `OverlayWindow::refresh_preview_thumbnail`, `OverlayWindow::set_preview_thumbnail`, `OverlayWindow::dismiss_popup`, `OverlayWindow::set_popup_menu`, `OverlayWindow::start_animation`, `OverlayWindow::step_animation`, `OverlayWindow::url_anchor` | overlay_window.hpp, window_appearance.hpp
[src/overlay_window.hpp](../src/overlay_window.hpp) | `OverlayWindow` | backdrop_capture.hpp, home_frame_loader.hpp, recent.hpp, popup_layout.hpp, design_theme.hpp, hud_layout.hpp, hud_animation.hpp, timeline_layout.hpp, volume_popover.hpp, overlay_frame.hpp, playlist_model.hpp, scrub_throttle.hpp, thumb_cache.hpp
[src/playback_controller.cpp](../src/playback_controller.cpp) — Команды, выбор медиа и сохранение позиции | `PlaybackController::engine_ready`, `PlaybackController::shutdown`, `PlaybackController::persist_position`, `PlaybackController::load_current`, `PlaybackController::select`, `PlaybackController::apply_import`, `PlaybackController::open_url`, `PlaybackController::open_stream`, `PlaybackController::dispatch`, `PlaybackController::end_of_file`, `PlaybackController::scrub`, `PlaybackController::set_volume`, `PlaybackController::adjust_volume`, `PlaybackController::set_speed` | playback_controller.hpp, playback_options.hpp, playback_events.hpp, playback_format.hpp
[src/playback_controller.hpp](../src/playback_controller.hpp) | `PlaybackController` | mpv_engine.hpp, playback_queue.hpp, player_settings.hpp, recent.hpp, scrub_throttle.hpp, smtc_controller.hpp
[src/playback_events.hpp](../src/playback_events.hpp) — Уведомления о конце файла и буферизации | `EndOfFile`, `BufferingNotice`, `completed_position` | —
[src/playback_format.cpp](../src/playback_format.cpp) | `format_speed_chip`, `format_speed_menu_label`, `format_media_time`, `format_remaining_time`, `format_seek_osd` | playback_format.hpp
[src/playback_format.hpp](../src/playback_format.hpp) | `format_speed_chip`, `format_speed_menu_label`, `format_media_time`, `format_remaining_time`, `format_seek_osd` | playback_options.hpp
[src/playback_options.hpp](../src/playback_options.hpp) — Лимиты и пресеты буфера, скорости, громкости, масштаба | `RamCachePreset`, `UpscalerPreset`, `ram_cache_preset`, `clamp_playback_speed`, `clamp_volume`, `clamp_zoom`, `zoom_from_percent`, `zoom_percent`, `clamp_upscaler_preset`, `upscaler_preset_label` | —
[src/playback_queue.cpp](../src/playback_queue.cpp) | `PlaybackQueue::start`, `PlaybackQueue::shutdown`, `PlaybackQueue::open`, `PlaybackQueue::open_launch`, `PlaybackQueue::submit`, `PlaybackQueue::open_url`, `PlaybackQueue::clear`, `PlaybackQueue::take_ready`, `PlaybackQueue::apply`, `PlaybackQueue::select`, `PlaybackQueue::next`, `PlaybackQueue::previous` | playback_queue.hpp
[src/playback_queue.hpp](../src/playback_queue.hpp) | `PlaybackQueue` | media_import.hpp
[src/playback_state.hpp](../src/playback_state.hpp) — Чистые структуры состояния (без Win32/libmpv) | `TrackInfo`, `ChapterInfo`, `CacheRange`, `PlaybackState` | quality.hpp
[src/player_settings.cpp](../src/player_settings.cpp) | `trim`, `read_flag`, `read_number`, `PlayerSettings::read`, `PlayerSettings::write` | player_settings.hpp, playback_options.hpp
[src/player_settings.hpp](../src/player_settings.hpp) | `PlayerSettings` | —
[src/playlist_import.cpp](../src/playlist_import.cpp) | `resolve_inputs`, `stream_item`, `include_siblings`, `prepare_import` | playlist_import.hpp, http_media_url.hpp, launch_inputs.hpp
[src/playlist_import.hpp](../src/playlist_import.hpp) | `resolve_inputs`, `prepare_import` | media_inputs.hpp, playlist_model.hpp
[src/playlist_model.cpp](../src/playlist_model.cpp) | `playlist_key`, `PlaylistModel::apply`, `PlaylistModel::clear`, `PlaylistModel::select`, `PlaylistModel::next`, `PlaylistModel::prev` | playlist_model.hpp
[src/playlist_model.hpp](../src/playlist_model.hpp) | `PlaylistItem`, `PlaylistBatch`, `PlaylistChange`, `PlaylistModel` | —
[src/playlist_viewport.hpp](../src/playlist_viewport.hpp) — Диапазон видимых строк и координаты выбора | `PlaylistViewport` | —
[src/popup_content.hpp](../src/popup_content.hpp) | `ActivePopupMenu`, `PopupAction`, `visit_popup_content` | playback_format.hpp, playback_state.hpp
[src/popup_layout.cpp](../src/popup_layout.cpp) | `compute_popup_layout`, `PopupLayout::hit_bounds`, `PopupLines::update`, `PopupLines::at` | popup_layout.hpp
[src/popup_layout.hpp](../src/popup_layout.hpp) | `PopupLayout`, `PopupCommand`, `PopupLine`, `PopupLines`, `compute_popup_layout` | hud_layout.hpp, popup_content.hpp
[src/quality.cpp](../src/quality.cpp) — Выбор качества | `leading_number`, `parse_variants`, `quality_options` | quality.hpp, http_media_url.hpp
[src/quality.hpp](../src/quality.hpp) | `StreamVariant`, `VideoTrack`, `QualityOption`, `parse_variants`, `quality_options` | —
[src/recent.cpp](../src/recent.cpp) | `history_file`, `valid`, `read_history`, `RecentVideos::load`, `RecentVideos::remember` | recent.hpp, playback_events.hpp, app_config.hpp, win_util.hpp
[src/recent.hpp](../src/recent.hpp) | `RecentVideo`, `RecentVideos` | —
[src/scrub_throttle.hpp](../src/scrub_throttle.hpp) — Троттлинг перемотки (50 мс) + немедленные Begin/Commit | `ScrubPhase`, `ScrubThrottle` | —
[src/single_instance.cpp](../src/single_instance.cpp) | `instance_name`, `find_published`, `SingleInstance::claim`, `SingleInstance::release`, `SingleInstance::forward`, `SingleInstance::publish`, `SingleInstance::retract`, `SingleInstance::read` | single_instance.hpp, launch_inputs.hpp
[src/single_instance.hpp](../src/single_instance.hpp) | `SingleInstance` | —
[src/smtc_controller.cpp](../src/smtc_controller.cpp) | `SmtcController::init`, `SmtcController::shutdown`, `SmtcController::update_playback`, `SmtcController::update_metadata`, `SmtcController::update_timeline` | smtc_controller.hpp
[src/smtc_controller.hpp](../src/smtc_controller.hpp) | `SmtcAction`, `SmtcController` | —
[src/startup_clock.hpp](../src/startup_clock.hpp) — Единая точка отсчёта времени с входа в wWinMain | `StartupTimings`, `startup_ms` | —
[src/taskbar_progress.cpp](../src/taskbar_progress.cpp) | `TaskbarProgress::init`, `TaskbarProgress::on_taskbar_created`, `TaskbarProgress::ensure_interface`, `TaskbarProgress::shutdown`, `TaskbarProgress::update` | taskbar_progress.hpp
[src/taskbar_progress.hpp](../src/taskbar_progress.hpp) | `TaskbarProgress` | —
[src/thumb_cache.cpp](../src/thumb_cache.cpp) | `ThumbCache::clear`, `ThumbCache::get`, `ThumbCache::put` | thumb_cache.hpp
[src/thumb_cache.hpp](../src/thumb_cache.hpp) | `ThumbFrame`, `ThumbCache` | —
[src/thumb_decoder.cpp](../src/thumb_decoder.cpp) | `ThumbDecoder::reset`, `ThumbDecoder::ensure_mpv`, `ThumbDecoder::load_media`, `ThumbDecoder::read_video_size`, `ThumbDecoder::decode` | thumb_decoder.hpp, win_util.hpp
[src/thumb_decoder.hpp](../src/thumb_decoder.hpp) | `mpv_handle`, `mpv_render_context`, `ThumbDecoder` | thumb_cache.hpp
[src/thumb_generator.cpp](../src/thumb_generator.cpp) | `ThumbGenerator::set_ready_callback`, `ThumbGenerator::shutdown`, `ThumbGenerator::set_media`, `ThumbGenerator::try_get_cached`, `ThumbGenerator::request_thumbnail`, `ThumbGenerator::worker_loop` | thumb_generator.hpp, thumb_decoder.hpp
[src/thumb_generator.hpp](../src/thumb_generator.hpp) | `ThumbGenerator` | thumb_cache.hpp, thumbnail_request.hpp
[src/thumbnail_request.hpp](../src/thumbnail_request.hpp) — Допустимые пути и интервалы для миниатюр | `ThumbnailRequest`, `supports_thumbnails` | —
[src/timeline_layout.cpp](../src/timeline_layout.cpp) | `compute_timeline_layout`, `TimelineLayout::contains`, `TimelineLayout::fraction_at`, `TimelineLayout::x_at`, `compute_timeline_preview` | timeline_layout.hpp
[src/timeline_layout.hpp](../src/timeline_layout.hpp) | `TimelineLayout`, `TimelinePreview`, `compute_timeline_layout`, `compute_timeline_preview` | hud_layout.hpp
[src/update_helper.cpp](../src/update_helper.cpp) — Запуск проверки обновлений и получение результата | `update_result_path`, `take_result`, `start` | update_helper.hpp, app_config.hpp, win_util.hpp
[src/update_helper.hpp](../src/update_helper.hpp) | `Result`, `Launch`, `take_result`, `start` | —
[src/upscaler_shaders.hpp](../src/upscaler_shaders.hpp) | `upscaler_shader_paths` | playback_options.hpp
[src/volume_popover.hpp](../src/volume_popover.hpp) | `VolumePopover` | hud_layout.hpp, playback_options.hpp
[src/win_util.cpp](../src/win_util.cpp) | `utf16_to_utf8`, `utf8_to_utf16`, `current_exe_path`, `write_file_atomically` | win_util.hpp
[src/win_util.hpp](../src/win_util.hpp) | `utf16_to_utf8`, `utf8_to_utf16`, `current_exe_path`, `write_file_atomically` | —
[src/window_appearance.cpp](../src/window_appearance.cpp) | `set_window_corners`, `control_brush`, `scaled`, `solid`, `round_path`, `draw_face`, `release_panel_bitmap`, `ensure_panel_bitmap`, `paint_over_panel`, `forward_and_repaint`, `shows_focus`, `paint_button`, `paint_progress`, `paint_label`, `paint_combo`, `invalidate_panel`, `refresh_panel`, `position_player_dialog`, `strip_system_frame`, `place_edit`, `theme_control`, `open_panel`, `close_panel`, `style_player_dialog` | window_appearance.hpp, overlay_window.hpp, ../resources/resource.h
[src/window_appearance.hpp](../src/window_appearance.hpp) | `OverlayWindow`, `DialogGlass`, `set_window_corners`, `style_player_dialog` | —
[src/window_geometry.hpp](../src/window_geometry.hpp) | `WindowBounds`, `fit_window_bounds` | —
[src/window_modes.cpp](../src/window_modes.cpp) — Переходы между режимами окна и восстановление размеров | `WindowModes::normal_bounds`, `WindowModes::enter_pip`, `WindowModes::leave_pip`, `WindowModes::toggle_fullscreen` | window_modes.hpp
[src/window_modes.hpp](../src/window_modes.hpp) | `WindowModes` | —
[tests/backdrop_lifetime.cpp](../tests/backdrop_lifetime.cpp) | `pump`, `run_capture_test`, `main` | backdrop_capture.hpp
[tests/extension_background.test.js](../tests/extension_background.test.js) — Фильтрация, лимит списка, выбор качества, подписи и передача потоков | `load` | —
[tests/http_media_url.cpp](../tests/http_media_url.cpp) | `main` | http_media_url.hpp
[tests/hud_animation.cpp](../tests/hud_animation.cpp) | `main` | hud_animation.hpp, popup_layout.hpp, timeline_layout.hpp
[tests/hud_layout.cpp](../tests/hud_layout.cpp) | `empty`, `inside`, `main` | hud_layout.hpp
[tests/ipc_bridge.cpp](../tests/ipc_bridge.cpp) — Связь с плеером в Windows | `connect`, `send`, `send_confirmed`, `wait_request`, `main` | ipc_bridge.hpp
[tests/json_text.cpp](../tests/json_text.cpp) | `main` | json_text.hpp
[tests/launch_inputs.cpp](../tests/launch_inputs.cpp) | `main` | launch_inputs.hpp
[tests/log_redaction.cpp](../tests/log_redaction.cpp) — Очистка адресов для журнала | `main` | log_redaction.hpp
[tests/media_request.cpp](../tests/media_request.cpp) — Проверка входных данных Bridge | `ascii`, `main` | media_request.hpp
[tests/overlay_frame.cpp](../tests/overlay_frame.cpp) | `main` | overlay_frame.hpp
[tests/overlay_input.cpp](../tests/overlay_input.cpp) — Ввод мыши, скраббинг, ресайз за 8 краёв/углов окна | `check_volume`, `main` | overlay_window.hpp
[tests/playback.cpp](../tests/playback.cpp) | `main` | playback_events.hpp, playback_state.hpp
[tests/playlist.cpp](../tests/playlist.cpp) — Очередь и импорт | `main` | media_import.hpp, media_inputs.hpp, playlist_model.hpp, playback_queue.hpp, playlist_viewport.hpp
[tests/popup_content.cpp](../tests/popup_content.cpp) | `main` | popup_layout.hpp
[tests/quality.cpp](../tests/quality.cpp) — Выбор качества | `main` | quality.hpp, hls_loader.hpp
[tests/recent.cpp](../tests/recent.cpp) | `main` | recent.hpp, app_config.hpp
[tests/scrub_throttle.cpp](../tests/scrub_throttle.cpp) | `main` | scrub_throttle.hpp
[tests/settings.cpp](../tests/settings.cpp) | `main` | upscaler_shaders.hpp, player_settings.hpp, playback_format.hpp
[tests/single_instance.cpp](../tests/single_instance.cpp) | `window_proc`, `forward_from_second`, `main` | single_instance.hpp
[tests/thumbnail_cache.cpp](../tests/thumbnail_cache.cpp) — Кэш миниатюр | `frame`, `main` | thumb_cache.hpp, thumbnail_request.hpp
[tests/thumbnails.cpp](../tests/thumbnails.cpp) — Миниатюры libmpv на видеофикстурах | `wmain` | thumb_generator.hpp, thumb_decoder.hpp, home_frame_loader.hpp
[tests/timeline_layout.cpp](../tests/timeline_layout.cpp) | `main` | timeline_layout.hpp
[tests/volume_popover.cpp](../tests/volume_popover.cpp) | `exercise`, `main` | volume_popover.hpp
[tests/window_geometry.cpp](../tests/window_geometry.cpp) | `main` | window_geometry.hpp

## Сборка, конфигурация, документация и ресурсы

Остальные файлы репозитория на момент сверки. Служебные файлы .gitkeep сохраняют структуру каталогов до установки зависимостей.

- [.gitignore](../.gitignore)
- [AGENTS.md](../AGENTS.md)
- [CMakeLists.txt](../CMakeLists.txt)
- [README.md](../README.md)
- [RELEASE_NOTES.md](../RELEASE_NOTES.md)
- [browser_extension/README.md](../browser_extension/README.md)
- [browser_extension/icon-128.png](../browser_extension/icon-128.png)
- [browser_extension/icon-16.png](../browser_extension/icon-16.png)
- [browser_extension/icon-32.png](../browser_extension/icon-32.png)
- [browser_extension/icon-48.png](../browser_extension/icon-48.png)
- [build_release.bat](../build_release.bat)
- [design/editor/README.md](../design/editor/README.md)
- [design/editor/assets/city.jpg](../design/editor/assets/city.jpg)
- [design/editor/assets/fields.jpg](../design/editor/assets/fields.jpg)
- [design/editor/assets/mountains.jpg](../design/editor/assets/mountains.jpg)
- [docs/FEATURES.md](../docs/FEATURES.md)
- [docs/PROJECT_HANDOFF.md](../docs/PROJECT_HANDOFF.md)
- [docs/REFACTORING.md](../docs/REFACTORING.md)
- [docs/SOURCE_INDEX.md](../docs/SOURCE_INDEX.md)
- [docs/chrome-web-store-privacy.md](../docs/chrome-web-store-privacy.md)
- [docs/chrome-web-store.md](../docs/chrome-web-store.md)
- [docs/TESTING.md](../docs/TESTING.md)
- [docs/development.md](../docs/development.md)
- [installer-bridge.iss](../installer-bridge.iss)
- [installer.iss](../installer.iss)
- [mpv.conf](../mpv.conf)
- [resources/app.ico](../resources/app.ico)
- [resources/app.manifest.in](../resources/app.manifest.in)
- [resources/logo.png](../resources/logo.png)
- [resources/version.h.in](../resources/version.h.in)
- [shaders/ANIME4K-LICENSE.txt](../shaders/ANIME4K-LICENSE.txt)
- [third_party/LICENSE.LGPL](../third_party/LICENSE.LGPL)
- [third_party/MPV-COPYRIGHT](../third_party/MPV-COPYRIGHT)
- [third_party/THIRD_PARTY.md](../third_party/THIRD_PARTY.md)
- [third_party/mpv/README.txt](../third_party/mpv/README.txt)
- [third_party/mpv/bin/.gitkeep](../third_party/mpv/bin/.gitkeep)
- [third_party/mpv/include/mpv/.gitkeep](../third_party/mpv/include/mpv/.gitkeep)
- [third_party/mpv/lib/.gitkeep](../third_party/mpv/lib/.gitkeep)
