# NoxPlayer · карта исходников

Корень репозитория содержит `src/main.cpp` и `CMakeLists.txt`. Если в папке поставки нет исходников, откройте [репозиторий NoxPlayer](https://github.com/evgen8246/NoxPlayer) и выберите ветку `main` или тег нужного выпуска. Перед правкой проверьте ветку и изменения командой `git status -sb`. Пути ниже указаны от корня репозитория.

## Где искать
- Запуск и второй экземпляр → src/main.cpp, launch_inputs.cpp, single_instance.cpp. Далее имена C++ относятся к src/.
- Обновление из настроек → main_window_settings.cpp через update_helper.cpp запускает установленный scripts/update-player.ps1. Статус и подтверждение обрабатывает диалог настроек. При закрытом диалоге итог установки сохраняется в update-result.ini. Скрипт получает SHA256SUMS.txt из последнего релиза плеера, проверяет загруженный EXE и запускает установщик из installer.iss для текущей папки. Проверка установки → scripts/test-installer.ps1.
- Окно и команды → main_window.cpp, main_window_layout.cpp, main_window_commands.cpp. Режимы окна, положение для восстановления и переходы Win32 → window_modes.cpp. Условия автоматического PiP и синхронизация HUD → main_window_layout.cpp. Воспроизведение → main_window_playback.cpp, playback_controller.cpp, mpv_engine.cpp, mpv_commands.cpp. PlaybackController открывает текущий элемент очереди и сохраняет позицию просмотра. Запуск libmpv и метаданные → mpv_startup.cpp, mpv_metadata.cpp.
- HUD → библиотека nox_hud. Жизненный цикл окна → overlay_window.cpp, события мыши → overlay_input.cpp, отрисовка → overlay_draw.cpp и overlay_graphics.cpp. Тест ввода Win32 → tests/overlay_input.cpp.
  - hud_animation.hpp синхронизирует анимации перед расчётом геометрии кадра. hud_layout.cpp задаёт расположение панелей, плейлиста и стартового экрана и определяет элемент под курсором.
  - Меню → popup_content.hpp задаёт порядок разделов и действия, popup_layout.cpp рассчитывает положение и прокрутку. PopupLines формирует видимые строки для подсветки и выбора. overlay_menus.cpp рисует плейлист и меню.
  - Шкала перемотки и положение превью → timeline_layout.cpp. Миниатюры → thumb_generator.cpp, thumb_decoder.cpp, thumb_cache.cpp.
  - Панель звука и положение ползунка → volume_popover.hpp. Изменения громкости ползунком и колесом применяет PlaybackController.
  - Стартовый экран и блики кнопок открытия → overlay_home.cpp. Кадры истории загружает home_frame_loader.cpp при открытии стартового экрана. При переходе к видео загрузка отменяется. Блики верхней панели → overlay_draw.cpp.
- Выбор файлов, ссылки и очередь → media_inputs.cpp, main_window_url.cpp, http_media_url.cpp, media_request.cpp, playback_queue.cpp, media_import.cpp, playlist_import.cpp, playlist_model.cpp. PlaybackQueue владеет очередью и импортом, объединяет повторные запуски и отменяет импорт при открытии URL или очистке очереди перед потоком Bridge. Настройки и история → player_settings.cpp, app_config.cpp, recent.cpp.
- Bridge → [манифест](browser_extension/manifest.json), [обработка запросов](browser_extension/background.js), [подписи источников](browser_extension/stream-label.js) и [список потоков](browser_extension/popup.js). На стороне Windows см. browser_registration.cpp и ipc_bridge.cpp. Расширение ждёт подтверждения запуска конкретного элемента libmpv через Native Messaging и двусторонний Named Pipe, затем ставит видео во вкладке на паузу. Проверка Native Messaging с локальным HTTP входит в scripts/test-windows.ps1 с параметром -UrlTest.
- Настройка Bridge → [установщик плеера](installer.iss) предлагает её до установки, [отдельный установщик](installer-bridge.iss) — на последней странице. [Помощник](browser_extension/install.ps1) открывает страницу расширений Chrome или Яндекс Браузера, ищет ID по пути или совпадению файлов известной копии и регистрирует Native Messaging. При другой распакованной копии показывает её версию и нужную папку. Имя из манифеста используется только для предупреждения. Проверки установленного моста → scripts/test-installer.ps1 и scripts/test-installed-bridge.cjs.
- См. также [реестр функций](docs/FEATURES.md), [описание проекта](docs/PROJECT_HANDOFF.md) и [отложенные проверки](docs/TESTING.md).

## Сборка и проверка
Из корня исходников в x64 Native Tools для VS 2022. Нужны CMake 3.24+, Windows SDK и 7-Zip. При отсутствии SDK проекта см. scripts/setup-libmpv.ps1 и scripts/setup-vulkan-loader.ps1 в docs/development.md.
1. Полная сборка — build_release.bat. Для уже настроенного каталога — cmake --build build-release --config Release --parallel.
2. Тесты — ctest --test-dir build-release -C Release --output-on-failure. Фильтр по имени через -R. Для теста расширения нужен Node.js.
3. Интеграционные сценарии Windows — scripts/test-windows.ps1 в PowerShell 7 с параметрами из .github/workflows/windows.yml. Оба установщика собираются в Inno Setup 6 по [руководству разработчика](docs/development.md).

## Поиск связей между модулями

Начинай с `rg` и точечного чтения исходников. Вызывай Graphify только если так не удалось прояснить нужную связь между модулями. Сверяй найденные связи с кодом.

Если граф устарел, обнови его из корня проекта командой `graphify extract ./src --code-only`. Такой граф охватывает только `src`. Связи с тестами и расширением проверяй в `tests` и `browser_extension`. Не включай сгенерированные файлы в коммит.

## Как проходит запрос

| Событие | Путь по исходникам | Что проверить при изменениях |
|---|---|---|
| Проводник, папка или повторный запуск | `launch_inputs` → `single_instance` → `media_inputs` → `playback_queue` → `playlist_import` → `playlist_model` | Относительные пути разрешаются до фонового импорта. Явный выбор файла сохраняется при добавлении соседних серий. |
| Смена серии | `PlaybackController::select` → `load_current` → `MpvEngine` | Готовность движка и завершение импорта могут прийти в любом порядке. При смене источника сохраняется позиция уходящего файла. |
| Конец видео | `playback_events.hpp` → `mpv_engine.cpp` → `PlaybackController::end_of_file` | При keep-open возможны повторные EOF. Отложенное событие обрабатывается один раз после пакета событий. Перемотка или смена файла отменяет ожидающее событие. |
| Поиск потока в браузере | `rememberRequestHeaders` → `recordStream` → `trimStreams` → `streamLabel` | Проверить документ фрейма, домен карточки, фильтр сегментов и сохранение плейлистов при заполнении списка. |
| Выбор источника в Bridge | `OPEN_IN_NOXPLAYER` → `qualityVariants` → `sendNativeStream` → `pauseVideo` | Варианты должны относиться к одному документу и иметь одинаковые заголовки. Пауза возможна после ответа `playing`. |
| Ссылка или Bridge | `main_window_url` или `ipc_bridge` → `media_request` → `playback_controller` | Учитывать заголовки источника, отмену старого запроса и привязку подтверждения к текущей загрузке. |
| Выбор качества | `hls_loader` → `hls_manifest` → `quality` и меню HUD | Проверить master-плейлист, сохранение позиции и новый запрос во время переключения. |
| Ввод и отрисовка | `overlay_input` → действия окна и контроллера → состояние кадра → `hud_animation`, `hud_layout` → `overlay_draw` | При анимации и прокрутке используйте одну геометрию для клика, подсветки и рисования. |
| Окно и мини-плеер | `main_window_layout` → `window_modes` и синхронизация OverlayWindow | Сверить положение видео и HUD, порядок окон, восстановление после максимизации и полноэкранного режима. |
| Команды Windows | `smtc_controller`, `main_window_commands`, `PlaybackController::dispatch`, `taskbar_progress` | Системная пауза, переход по очереди и прогресс панели задач должны отражать состояние движка. |

Стрелки показывают этапы обработки. Точные вызовы ищите по [указателю исходников и Graphify](docs/SOURCE_INDEX.md). Разбор изменений с привязкой к коммитам — в [истории рефакторинга](docs/REFACTORING.md).
