# Разработка NoxPlayer

> Описание архитектуры и история выпусков находятся в [PROJECT_HANDOFF.md](PROJECT_HANDOFF.md), реестр функций — в [FEATURES.md](FEATURES.md). [Последний стабильный выпуск](https://github.com/evgen8246/NoxPlayer/releases/latest).

## Сборка Windows x64

После сборки `ctest` также проверяет очистку URL в журнале, восстановление геометрии окна с учётом DPI и повторный захват фона. Тест `backdrop-lifetime` пропускается, если Windows или графический драйвер не поддерживает захват.

Нужны Visual Studio 2022 с рабочей нагрузкой C++ для классических приложений, Windows SDK, CMake 3.24 или новее и 7-Zip в `PATH`. Для установщика нужен Inno Setup 6. Откройте **x64 Native Tools Command Prompt** и из корня репозитория выполните:

```cmd
powershell -NoProfile -File scripts/setup-libmpv.ps1
powershell -NoProfile -File scripts/setup-vulkan-loader.ps1
build_release.bat
ctest --test-dir build-release -C Release --output-on-failure
```

Скрипты проверяют SHA‑256 закреплённых пакетов. Первый устанавливает libmpv и FFmpeg для тестовых видео и создаёт импортную библиотеку MSVC. Второй собирает Vulkan Loader из исходников. Раскладка SDK описана в [инструкции](../third_party/mpv/README.txt).

`build_release.bat` пересоздаёт каталог `dist/`. Для установки скомпилируйте [installer.iss](../installer.iss) в Inno Setup. Установщик выводится в `out_installer/`. Для портативного запуска сохраняйте все файлы `dist/` вместе.

Для отдельного установщика Bridge используйте [installer-bridge.iss](../installer-bridge.iss). Передайте версию из манифеста расширения как параметр Inno Setup.

```powershell
$version = (Get-Content browser_extension/manifest.json -Raw | ConvertFrom-Json).version
ISCC.exe "/DBridgeVersion=$version" installer-bridge.iss
```

## Устройство проекта

| Участок | Ответственность |
|---|---|
| [main.cpp](../src/main.cpp), [main_window.cpp](../src/main_window.cpp) | Запуск приложения, флаги `--native-host` / `--register-browser <ID>` / `--register-chrome-store <ID>`, сообщения Win32 и координация модулей |
| [main_window_layout.cpp](../src/main_window_layout.cpp) | Геометрия окна, fullscreen, расчёт перекрытия Z-order (`DWMWA_EXTENDED_FRAME_BOUNDS` + `CombineRgn`) и мини-окно (PiP) |
| [main_window_playback.cpp](../src/main_window_playback.cpp) | Загрузка медиа, автопереход, связь с HUD, SMTC и панелью задач |
| [main_window_commands.cpp](../src/main_window_commands.cpp), [main_window_url.cpp](../src/main_window_url.cpp), [main_window_settings.cpp](../src/main_window_settings.cpp) | Контекстное меню, диалоги файлов, URL и настроек |
| [design_theme.hpp](../src/design_theme.hpp), [window_appearance.cpp](../src/window_appearance.cpp) | Константы темы из `design/editor/theme.js` и оформление диалогов: непрозрачные элементы управления поверх размытого фона из оверлея |
| [overlay_glass.cpp](../src/overlay_glass.cpp), [backdrop_capture.cpp](../src/backdrop_capture.cpp) | Стекло темы: размытие, насыщенность и яркость фона, тени и блик. Кадр видео под HUD приходит из `Windows.Graphics.Capture`, захват работает только пока видны HUD, плейлист, сообщение или диалог. До Windows 11 и на программном рендере стекло над видео рисуется без размытия. |
| [ipc_bridge.cpp](../src/ipc_bridge.cpp), [media_request.cpp](../src/media_request.cpp) | Мост Native Messaging хранит последний запрос до готовности окна. Разбор полей и проверка схемы HTTP(S) выполняются в ядре. |
| [single_instance.cpp](../src/single_instance.cpp), [launch_inputs.cpp](../src/launch_inputs.cpp) | Передача файлов из Проводника работающему плееру с тем же каталогом настроек. |
| [browser_registration.cpp](../src/browser_registration.cpp), [json_text.cpp](../src/json_text.cpp) | Регистрация в реестре HKCU для Chrome/Edge; разбор и экранирование JSON (переносимый) |
| [hud_layout.hpp](../src/hud_layout.hpp), [hud_layout.cpp](../src/hud_layout.cpp) | Расположение элементов HUD, стартового экрана и плейлиста, определение элемента под курсором |
| [timeline_layout.cpp](../src/timeline_layout.cpp), [volume_popover.hpp](../src/volume_popover.hpp) | Координаты перемотки и миниатюр, наведение на панель громкости и перетаскивание ползунка |
| [popup_content.hpp](../src/popup_content.hpp), [popup_layout.cpp](../src/popup_layout.cpp) | Порядок и состояние пунктов меню, размещение и прокрутка |
| [browser_extension/](../browser_extension/) | Расширение Manifest V3 `NoxPlayer Bridge` v1.3.7 (`chrome.storage.session`, `onBeforeSendHeaders` + `onHeadersReceived`, выбор качества, помощник `install.bat`) |
| [mpv_engine.cpp](../src/mpv_engine.cpp), [playback_state.hpp](../src/playback_state.hpp) | Сеанс libmpv, открытие медиа и обработка событий |
| [mpv_commands.cpp](../src/mpv_commands.cpp), [mpv_metadata.cpp](../src/mpv_metadata.cpp), [mpv_log.cpp](../src/mpv_log.cpp) | Управление воспроизведением, чтение свойств и освобождение узлов libmpv, журнал |
| [playback_events.hpp](../src/playback_events.hpp), [playback_options.hpp](../src/playback_options.hpp), [playback_format.cpp](../src/playback_format.cpp) | Автопереход, буферизация, общие лимиты и форматирование |
| [overlay_menus.cpp](../src/overlay_menus.cpp), [playlist_viewport.hpp](../src/playlist_viewport.hpp) | Меню, отрисовка видимых строк плейлиста и выбор строки мышью |
| [overlay_window.cpp](../src/overlay_window.cpp), [overlay_input.cpp](../src/overlay_input.cpp), [overlay_draw.cpp](../src/overlay_draw.cpp), [overlay_home.cpp](../src/overlay_home.cpp), [overlay_graphics.cpp](../src/overlay_graphics.cpp) | Жизненный цикл HUD, обработка ввода и изменения размера окна, стартовая страница, мини-окно, ползунок громкости, кэш `IDWriteTextLayout` и ресурсы DirectX |
| [playback_queue.cpp](../src/playback_queue.cpp), [playlist_model.cpp](../src/playlist_model.cpp) | Правила замены и пополнения очереди, отмена импорта и выбор текущего элемента. |
| [media_import.cpp](../src/media_import.cpp), [media_inputs.cpp](../src/media_inputs.cpp), [playlist_import.cpp](../src/playlist_import.cpp) | ImportWorker обрабатывает задания в фоне. prepare_import формирует записи и выбирает файл среди соседних видео. Готовая группа применяется в потоке окна. |
| [home_frame_loader.cpp](../src/home_frame_loader.cpp) | Загрузка кадров истории при открытии стартового экрана. При переходе к видео текущая партия отменяется. Битмапы Direct2D создаёт поток интерфейса. |
| [thumb_generator.cpp](../src/thumb_generator.cpp), [thumb_decoder.cpp](../src/thumb_decoder.cpp), [thumb_cache.cpp](../src/thumb_cache.cpp) | Рабочий поток миниатюр, ленивый libmpv (`MPV_RENDER_API_TYPE_SW`) и LRU |
| [player_settings.cpp](../src/player_settings.cpp), [app_config.cpp](../src/app_config.cpp), [smtc_controller.cpp](../src/smtc_controller.cpp), [taskbar_progress.cpp](../src/taskbar_progress.cpp) | Настройки, системные медиакнопки и прогресс на панели задач |

Для работы над макетом используйте [конструктор дизайна](../design/editor/README.md). Нативный интерфейс определяется ресурсами и кодом Win32. Проверяя стартовую страницу, используйте отдельный каталог NOXPLAYER_CONFIG_DIR с несколькими незавершёнными локальными файлами в recent.txt. После загрузки libmpv проверьте соответствие кадров файлам, а при наведении — блики кнопок открытия и верхней панели. Пакеты содержат [mpv.conf](../mpv.conf), а режим буферизации и проверку TLS при открытии URL задаёт `MpvEngine` через параметры конкретного сетевого файла.

## Обновление и установка

Из [диалога настроек](../src/main_window_settings.cpp) установленный плеер через [модуль обновления](../src/update_helper.cpp) запускает [update-player.ps1](../scripts/update-player.ps1). Скрипт проверяет выпуск на GitHub и передаёт сообщения в настройки через `WM_COPYDATA`. Загрузка начинается только после нажатия «Скачать и установить». Скрипт сверяет SHA‑256 установщика с `SHA256SUMS.txt` и запускает тихую установку в текущую папку. Если настройки уже закрыты, результат подтверждённого обновления сохраняется в `update-result.ini` в папке настроек до следующего открытия диалога. Портативная версия обновляется вручную.

Оба установщика используют [один помощник Bridge](../browser_extension/install.ps1). При обычной установке плеера задача `browserext` выбирается до копирования файлов. Отдельный установщик запускает помощник с последней страницы. При тихой установке оба пропускают интерактивную настройку.

## Границы модулей

[WindowModes](../src/window_modes.cpp) хранит текущий режим и положение окна для восстановления. При входе в PiP из полноэкранного режима плеер сначала восстанавливает окно. Автоматический PiP запоминает, нужно ли вернуться в полноэкранный режим при активации. Для сохранения размеров при выходе используются координаты обычного окна из `WINDOWPLACEMENT`.

CMake собирает переносимое ядро `nox_core` для приложения и тестов. На Windows приложение и [тест ввода](../tests/overlay_input.cpp) используют общую библиотеку `nox_hud`. Тест отправляет сообщения мыши в скрытое окно на потоке HUD и проверяет значения громкости, отпускание ползунка и потерю захвата. Разбор `player.ini` работает с потоками C++. За каталог и атомарную замену файла в Windows отвечает `AppConfig`. Неизвестные ключи и некорректные значения пропускаются. Точные лимиты кэша и время опережающего чтения задаёт таблица `kRamCachePresets`.

[PlaybackController](../src/playback_controller.cpp) обрабатывает команды воспроизведения, переходы по очереди, выбор скорости и громкости, открытие URL и потоков Bridge. Контроллер открывает выбранный элемент после готовности движка и сохраняет позицию локального файла перед сменой медиа и закрытием. Состояние воспроизведения предоставляет `MpvEngine`. Выбор файлов разбирает [media_inputs.cpp](../src/media_inputs.cpp), а `PlaybackQueue` управляет импортом и объединяет повторные запуски из Проводника.

`MainWindow` владеет движком, очередью и историей просмотра. Оверлей читает их по константным ссылкам в потоке UI. Для подсветки и выбора карточки используется единая проверка `home_card_at`. Рабочие потоки импорта и миниатюр передают результаты через очереди и уведомления. Изменять модели из рабочих потоков нельзя.

При прокрутке `PlaylistViewport` вычисляет диапазон видимых строк и индекс строки под курсором в DIP. Заголовок и нижние кнопки исключены из области выбора. При смене медиа сбрасываются перетаскивание и превью. Для URL генератор миниатюр пропускает инициализацию декодера.

## Запуск и диагностика задержек

После чтения `player.ini` приложение создаёт основное окно. Фоновый поток создаёт устройство D3D11 и декодирует логотип ([overlay_graphics.cpp](../src/overlay_graphics.cpp)). Когда интерфейс готов (`kMsgGraphicsReady`), второй поток загружает DLL и инициализирует libmpv ([mpv_startup.cpp](../src/mpv_startup.cpp)). Рабочие потоки публикуют результат через сообщения окна. Поток UI дожидается завершения соответствующего потока перед использованием результата. При закрытии незавершённые операции завершаются до освобождения ресурсов.

Импорт файлов можно начать сразу. Если движок ещё загружается, после его запуска откроется текущий элемент очереди. Системные медиакнопки и прогресс на панели задач подключаются после первого события воспроизведения. Поток миниатюр и ленивый декодер libmpv создаются только при первом запросе превью локального файла.

В `mpv.log` строки `[startup]` показывают миллисекунды от входа в `wWinMain`. Все значения отсчитываются от одной точки. Складывать их не нужно.

| Поле | Событие |
|---|---|
| `entry_ms`, `settings_ms` | Начало создания окна после COM и чтение настроек |
| `class_ms`, `owner_ms` | Регистрация класса и создание основного окна |
| `frame_ms`, `overlay_ms` | Оформление рамки и создание окна панели управления |
| `workers_ms` | Запущены фоновые потоки движка и графики |
| `shown_ms`, `window_ms` | Вызов показа окна и первая обработка `UpdateWindow` |
| `library_ms` | Разрешены отложенные импорты libmpv |
| `engine_ms` | Завершилась инициализация libmpv |
| `hud_ms` | Завершилась первая попытка отрисовать панель управления |
| `playback_ms` | Обработано первое событие `MPV_EVENT_PLAYBACK_RESTART` |

При запуске без файла `playback_ms` включает время до выбора медиа. Для сравнения версий запускайте их с одинаковым локальным видео. Пример для PowerShell 7 на Windows

```powershell
./scripts/measure-startup.ps1 -Player ./dist/NoxPlayer.exe -Video 'C:\Video\sample.mkv' -CompareRelease -IncludeSpaced
```

[Скрипт измерений](../scripts/measure-startup.ps1) скачивает портативную версию 1.3.0 и сверяет SHA-256 при указании `-CompareRelease`. Это фиксированный эталон замеров до оптимизаций запуска. Для сравнения с любым другим выпуском распакуйте его портативный ZIP и укажите `-Baseline` с путём к её EXE. Без этих параметров тест запускает только выбранную версию. Закройте другие экземпляры плеера перед сравнением.

Для каждого запуска создаётся отдельный каталог настроек. Внешний таймер стартует перед созданием процесса и включает работу загрузчика Windows. Тест проверяет ответ главного окна на `WM_NULL` и первое сообщение `Playback restarted` в журнале. Это приближённая оценка начала воспроизведения. Момент вывода кадра на экран зависит также от драйвера и монитора. После одного прогрева скрипт чередует сборки и выводит медиану пяти запусков. Флаг `-IncludeSpaced` повторяет сравнение с паузой 1,25 с до каждого запуска. Пауза не входит в замер. Отдельно проверяются три закрытия сразу после появления окна.

## Проверки

Для быстрой проверки расширения выполните `node tests/extension_background.test.js`. Для проверки регистрации и передачи видео в Chrome на чистой Windows используйте PowerShell 7 и Node.js. Для генерации видео нужен `third_party/mpv/bin/ffmpeg.exe` из `scripts/setup-libmpv.ps1`. После сборки обоих установщиков из корня проекта выполните

```powershell
$installer = (Resolve-Path ./out_installer/NoxPlayer_Setup_1.6.21.exe).Path
$bridgeInstaller = (Resolve-Path ./out_installer/NoxPlayer_Bridge_Setup.exe).Path
$chrome = "$env:ProgramFiles/Google/Chrome/Application/chrome.exe"
./scripts/test-installer.ps1 -Installer $installer -BridgeInstaller $bridgeInstaller -Browser $chrome
./scripts/test-installer.ps1 -Installer $installer -Browser $chrome -Upgrade -UpgradeFrom 1.6.14
./scripts/test-installer.ps1 -Installer $installer -Browser $chrome -Upgrade -UpgradeFrom 1.6.19
```

Сценарии Яндекс Браузера вынесены в [отложенные проверки](deferred-checks.md).

Переносимые тесты (`nox_core`) проверяют разбор JSON, геометрию HUD, меню, ползунок громкости, очередь, отмену импорта, геометрию списка, перемотку, разбор URL, чтение и запись настроек, обработку конца файла, буферизацию и кэш миниатюр. Если установлен Node.js, `ctest` запускает и тест расширения браузера. На Windows добавляются `overlay-input`, `backdrop-lifetime`, `recent`, `single-instance` и `ipc-bridge`, а `thumbnails-test` запускается из `scripts/test-windows.ps1` на реальных видеофикстурах. Для [backdrop-lifetime](../tests/backdrop_lifetime.cpp) код 77 означает пропуск проверки. Такое возможно при сбое инициализации WinRT, D3D11, создания окна или пробного захвата. В этом случае для проверки дескрипторов повторите `ctest --test-dir build-release -C Release -R backdrop-lifetime -V` в интерактивном сеансе Windows. Для переносимой сборки нужен компилятор C++20 с поддержкой `std::format` (например, GCC 14). На Linux выполните

```sh
cmake -S . -B build-tests -DBUILD_PLAYER=OFF -DBUILD_TESTING=ON
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

[Windows CI](../.github/workflows/windows.yml) собирает Release x64 на Windows Server 2022 и 2025. Тесты охватывают распакованный портативный пакет, установленную копию, двойной клик для входа и выхода из полного экрана, кнопку плейлиста в развёрнутом окне, миниатюры через `libmpv`, перетаскивание ползунка громкости в обычном окне и мини-плеере, перемотку и возобновление просмотра. Диалог URL проверяется на локальном HTTP-видео, HTTP 404 и HTTPS с недоверенным сертификатом. Также проверяются запись и удаление временного кэша, чистая установка, удаление и отдельная установка и удаление Bridge, обновление плеера с 1.1.0 на Server 2022 и с 1.6.14 и 1.6.19 на Server 2025. Скрипт `scripts/test-windows.ps1` запускается через **PowerShell 7 (`pwsh`)**. [Проверки выпуска 1.6.20](https://github.com/evgen8246/NoxPlayer/actions/runs/52590463746)

Проверки выпуска 1.6.21 прошли на Windows Server 2022 и 2025. Обновление 1.6.20 → 1.6.21 подтверждено через настройки установленного плеера на Windows 29 декабря 2026 года. При запуске плеера из тестовой оболочки Windows PowerShell должен видеть системные модули через PSModulePath. При отсутствии Get-FileHash помощник сообщает об ошибке проверки установщика. [Прогон выпуска](https://github.com/evgen8246/NoxPlayer/actions/runs/52603126553).

Для ручного QA на физических ПК остаются аппаратные медиакнопки, видеокарты, мониторы с разным DPI, дорожки и внешние субтитры. Сканирование папок отменяется между файловыми операциями. Если сетевой вызов завис в ОС, закрытие может ждать его возврата.

## Выпуск

Обновите версию в `project()` файла CMakeLists.txt и заметки к выпуску. Ресурсы EXE и манифест получают версию из CMake, установщик — из собранного EXE. После проверок тег `vX.Y.Z` запускает сборку и публикацию. GitHub Actions публикует оба установщика, портативный ZIP, два ZIP расширения и `SHA256SUMS.txt` только после прохождения обеих Windows-сборок и сверки SHA‑256. Пакеты для публикации берутся из сборки Windows Server 2022.

## Повторная проверка старых выпусков

Сегодняшний выпуск — [1.6.21](https://github.com/evgen8246/NoxPlayer/releases/tag/v1.6.21). В списке выпусков также остаются [1.0.0](https://github.com/evgen8246/NoxPlayer/releases/tag/v1.0.0) и [1.6.20](https://github.com/evgen8246/NoxPlayer/releases/tag/v1.6.20). Для версий без страницы выпуска используйте `git tag --list` и `git show <тег>:<путь>`. Старые адреса тестовых файлов внутри тега v1.6.20 после очистки релизов недоступны. Для повторения CI используйте скрипты из main начиная с 17c3216. [Прогон после переноса](https://github.com/evgen8246/NoxPlayer/actions/runs/52594458450).

| Файл в v1.0.0 | Назначение | Где закреплён SHA‑256 |
|---|---|---|
| NoxPlayer-test-baseline-1.3.0-win-x64.zip | Сравнение времени запуска | [measure-startup.ps1](../scripts/measure-startup.ps1) |
| NoxPlayer-test-baseline-setup-1.1.0.exe | Обновление на Server 2022 | [test-installer.ps1](../scripts/test-installer.ps1) |
| NoxPlayer_Setup_1.6.14.exe и NoxPlayer_Setup_1.6.19.exe | Обновления на Server 2025 | [test-installer.ps1](../scripts/test-installer.ps1) |

Перед переносом этих файлов сверяйте хеши, обновляйте ссылки в обоих скриптах и проверяйте CI по push в main. При сборке по тегу сравнение времени запуска с архивом пропускается. Для автообновления важны метка Latest у выпуска плеера, имя установщика и запись о нём в SHA256SUMS.txt.
