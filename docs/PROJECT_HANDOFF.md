# NoxPlayer — описание проекта, история стадий и handoff для разработки

> **Актуальная версия:** `1.6.19` ([релиз v1.6.19](https://github.com/evgen8246/NoxPlayer/releases/tag/v1.6.19))<br>
> **Реестр всех функций:** [docs/FEATURES.md](FEATURES.md)<br>

> **Основная ветка** — `main`. Исходники выпуска закреплены тегом `v1.6.19`. Для сборки и проверки см. [руководство разработчика](development.md), для подключения Bridge 1.3.5 — [инструкцию расширения](../browser_extension/README.md).
> **Репозиторий:** https://github.com/evgen8246/NoxPlayer  
> **Назначение документа:** полная техническая точка входа для любого разработчика или AI-агента, продолжающего работу над NoxPlayer без контекста прошлых сессий.

---

## 1. Общее описание и стек

**NoxPlayer** (ранее **MiniPlayer**) — нативный минималистичный видеоплеер для **Windows x64** с безрамочным окном, кастомным плоским «стеклянным» HUD-оверлеем и встроенным мостом для воспроизведения HLS/DASH-потоков из браузера (в первую очередь **Kodik**).

- **Язык и стандарт:** C++20, MSVC (`/W4 /permissive- /utf-8 /EHsc`), CMake 3.24+
- **Видеодвижок:** `libmpv` (`libmpv-2.dll`, LGPL-сборка из `zhongfly/mpv-winbuild`) + `vulkan-1.dll` (собирается из исходников Khronos). Миниатюры локальных файлов рендерятся напрямую через `libmpv` (`MPV_RENDER_API_TYPE_SW`), отдельный `ffmpeg.exe` в дистрибутив не входит.
- **Окно и UI:**
  - `MainWindow` — `WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU`, без системной шапки/рамки (`WM_NCCALCSIZE`, `WM_NCPAINT`, `WM_NCACTIVATE`, `DWMWA_USE_IMMERSIVE_DARK_MODE`, `DWMWA_COLOR_NONE`).
  - `OverlayWindow` — отдельное owned-окно с Direct3D 11 + Direct2D 1.1 + DirectComposition + DirectWrite (`WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TOOLWINDOW`).
- **Интеграции Windows:** SMTC (системные медиакнопки через WinRT ABI), прогресс на панели задач (`ITaskbarList3`), Native Messaging host (HKCU Chrome/Edge) + Named Pipe (`\\.\pipe\MiniPlayerIpc`).
- **Хранилище данных:** `%APPDATA%\MiniPlayer\` (имя каталога сохранено для совместимости; переопределяется абсолютным путём в `NOXPLAYER_CONFIG_DIR`).
- **Установщик и CI:** Inno Setup 6 (`installer.iss`, `installer-bridge.iss`), GitHub Actions (`.github/workflows/windows.yml` на `windows-2022` и `windows-2025`).

### Жёсткие архитектурные и визуальные правила
1. **Стиль стекла HUD и тема:** цвета, прозрачность, ободки и базовые размеры элементов заданы в [design_theme.hpp](../src/design_theme.hpp) (макет в `design/editor/theme.js`). `draw_themed_glass()` ([overlay_glass.cpp](../src/overlay_glass.cpp)) повторяет CSS конструктора: размывает и подкрашивает фон, рисует тень, заливку, блик в полную силу темы и ободок. Кадр видео для размытия даёт [backdrop_capture.cpp](../src/backdrop_capture.cpp) (`Windows.Graphics.Capture`, Windows 11). Диалоги (`IDD_SETTINGS`, `IDD_OPEN_URL`) непрозрачны: их фон — готовая картинка из `copy_dialog_backdrop()`, поэтому прозрачность темы (`54%` и `22%`) не затрагивает текст и поля.
2. **Не парсить Kodik в C++:** ссылки обфусцируются и живут ограниченное время. Перехват `.m3u8`/`.mpd` + заголовков (`Referer`, `Origin`, `User-Agent`, `Cookie`) выполняется в браузерном расширении MV3 через `chrome.webRequest.onBeforeSendHeaders` со `["requestHeaders", "extraHeaders"]`.
3. **Сброс заголовков на локальных файлах:** `MpvEngine::load_file()` обязан очищать `referrer`, `user-agent`, `http-header-fields` и `force-media-title`, чтобы они не протекали из предыдущего сетевого потока.
4. **Миниатюры:** `ThumbGenerator` обслуживает шкалу времени. Стартовый экран использует отдельный фоновый поток и `ThumbDecoder` для локальных файлов из истории. Декодирование стартует после инициализации libmpv.
5. **Автоскрытие курсора:** `ShowCursor(FALSE)` действует на весь поток Win32 — нельзя скрывать курсор при открытых диалогах/меню, потере фокуса или выходе курсора за пределы окна плеера.
6. **Безрамочный ресайз:** прозрачный `OverlayWindow` перехватывает ввод, поэтому ресайз за 8 краёв/углов (`8 DIP`) реализован через `hit_test_resize_border()` + `WM_SETCURSOR` + `SendMessageW(owner_hwnd_, WM_NCLBUTTONDOWN, hit, 0)`.
7. **Пакетные тесты координат:** при любом изменении расположения элементов HUD в `src/overlay_draw.cpp` / `overlay_window.hpp` необходимо синхронно обновлять координаты кликов в `scripts/test-windows.ps1` (`ClickUrlButton`, `SendTimelineMouse`).

---

## 2. Карта проекта и направление зависимостей

```text
NoxPlayer/
├── CMakeLists.txt                # Проект CMake, переносимые тесты + NoxPlayer WIN32
├── build_release.bat             # Сборка Release x64 и упаковка dist/
├── installer.iss                 # Inno Setup 6 установщик (out_installer/, включает browser_extension/)
├── installer-bridge.iss          # Отдельный установщик Bridge
├── mpv.conf                      # Базовый конфиг libmpv + HLS/RAM-буфер + reconnect
├── README.md                     # Пользовательское руководство
├── RELEASE_NOTES.md              # Заметки к текущему релизу
├── .github/workflows/windows.yml # CI: windows-2022, windows-2025, publish по тегу vX.Y.Z
├── browser_extension/            # Расширение для Google Chrome и Яндекс Браузера NoxPlayer Bridge v1.3.5 (MV3)
│   ├── manifest.json             # permissions: webRequest, tabs, scripting, nativeMessaging, storage
│   ├── background.js             # Перехват .m3u8/.mpd, chrome.storage.session, фильтр типов webRequest
│   ├── popup.html / popup.js     # UI списка потоков с логотипом NoxPlayer и защитой от двойного клика
│   ├── install.bat / install.ps1 # Выбор браузера, поиск ID и регистрация Native Messaging
│   └── README.md                 # Установка и регистрация расширения
├── design/
│   └── editor/                   # Интерактивный конструктор дизайна (index.html, theme.js, app.js, style.css)
├── docs/
│   ├── development.md            # Инструкция по сборке, тестам и выпуску
│   ├── FEATURES.md               # Функции и соответствующие исходники
│   ├── deferred-checks.md        # Проверки, для которых пока нет окружения
│   ├── chrome-web-store.md       # Материалы для будущей публикации
│   ├── chrome-web-store-privacy.md # Политика конфиденциальности Bridge
│   └── PROJECT_HANDOFF.md        # Этот документ
├── resources/
│   ├── app.ico, app.manifest.in  # Иконка (16–256 px), PerMonitorV2, longPathAware
│   ├── version.h.in              # Версия EXE из project() в CMakeLists.txt
│   ├── NoxPlayer.rc, resource.h  # VS_VERSION_INFO, IDD_OPEN_URL, IDD_SETTINGS
├── scripts/
│   ├── setup-libmpv.ps1          # Загрузка проверенных по SHA-256 libmpv (и FFmpeg только для CI-тестов), генерация mpv.lib
│   ├── setup-vulkan-loader.ps1   # Сборка Vulkan Loader из исходников
│   ├── measure-startup.ps1       # Замеры отклика окна и начала воспроизведения
│   ├── update-player.ps1         # Проверка версии, загрузка и проверка установщика
│   ├── package-chrome-extension.ps1 # ZIP для магазина
│   ├── test-installed-bridge.cjs  # Проверка установленного моста в браузере
│   ├── test-windows.ps1          # E2E-проверки на PowerShell 7 (плейлист, скраб, миниатюры, HTTP/HTTPS URL)
│   └── test-installer.ps1        # Проверка чистой установки, удаления и обновления с 1.1.0 и 1.6.14
├── src/
│   ├── main.cpp                  # wWinMain: CLI-флаги --native-host и --register-browser <ID>
│   ├── app_config.hpp/.cpp       # player.ini и конфигурационный каталог
│   ├── design_theme.hpp          # Константы цветов, прозрачности и геометрии темы (по theme.js)
│   ├── window_appearance.hpp/.cpp # Оформление диалогов (размытый фон из оверлея, поля, кнопки, переключатели)
│   ├── overlay_glass.cpp         # Стекло темы: размытие фона, тени, блик, фон диалогов
│   ├── backdrop_capture.hpp/.cpp # Кадр видео под HUD (Windows.Graphics.Capture)
│   ├── recent.hpp/.cpp           # История недавних локальных видео
│   ├── player_settings.hpp/.cpp  # Переносимый разбор и запись настроек
│   ├── playback_options.hpp      # Лимиты и пресеты буфера, скорости, громкости, масштаба
│   ├── playback_format.hpp/.cpp  # Форматирование времени, скорости и перемотки
│   ├── browser_registration.cpp  # Регистрация Native Messaging для текущего пользователя
│   ├── media_request.hpp/.cpp    # Разбор запроса Bridge и проверка URL
│   ├── ipc_bridge.hpp/.cpp       # Native Messaging (Win32 ReadFile/WriteFile, UTF-8/Unicode JSON) + Named Pipe
│   ├── main_window.hpp/.cpp      # Главное окно, цикл сообщений, автоскрытие курсора
│   ├── main_window_layout.cpp    # Геометрия окна, fullscreen, расчёт перекрытия Z-order и мини-окно (PiP)
│   ├── main_window_playback.cpp  # Смена медиа, SMTC, taskbar и автопереход
│   ├── main_window_commands.cpp  # Контекстное меню ПКМ, диалоги файлов/субтитров, зум, громкость
│   ├── main_window_url.cpp       # Диалог открытия прямой HTTP/HTTPS-ссылки (IDD_OPEN_URL)
│   ├── main_window_settings.cpp  # Диалог настроек (IDD_SETTINGS), живое применение лимитов ОЗУ-кэша
│   ├── mpv_engine.hpp/.cpp       # Сеанс libmpv: load_file, load_stream, обработка событий
│   ├── startup_clock.hpp         # Единая точка отсчёта времени с входа в wWinMain
│   ├── mpv_startup.cpp           # Фоновая загрузка DLL и инициализация libmpv
│   ├── mpv_commands.cpp          # Команды воспроизведения, перемотка и кэш
│   ├── mpv_metadata.cpp          # Чтение дорожек, глав и состояния кэша
│   ├── mpv_log.cpp               # Журнал libmpv
│   ├── playback_events.hpp       # Уведомления о конце файла и буферизации
│   ├── playback_state.hpp        # Чистые структуры состояния (без Win32/libmpv)
│   ├── overlay_window.hpp/.cpp   # Жизненный цикл оверлея, анимации, DPI, миниатюра
│   ├── overlay_graphics.cpp      # D3D11, DXGI, D2D1.1, DirectComposition, кэш кистей
│   ├── overlay_draw.cpp          # Геометрия HUD, компактная верхняя панель, мини-окно, ползунок громкости, тултипы, OSD
│   ├── overlay_home.cpp          # Стартовая страница, карточки недавних видео и зона перетаскивания
│   ├── overlay_menus.cpp         # Всплывающие меню (скорость, аудио/субтитры с обрезкой/скроллом) и панель плейлиста
│   ├── playlist_viewport.hpp     # Диапазон видимых строк и координаты выбора
│   ├── overlay_input.cpp         # Ввод мыши, скраббинг, ресайз за 8 краёв/углов окна
│   ├── playback_queue.hpp/.cpp   # Открытие, добавление в очередь и отмена импорта
│   ├── playlist_import.hpp/.cpp  # Подготовка элементов плейлиста
│   ├── media_import.hpp/.cpp     # Фоновое сканирование папок с отменой
│   ├── media_inputs.hpp/.cpp     # Фильтрация расширений, натуральная сортировка
│   ├── playlist_model.hpp/.cpp   # Очередь воспроизведения
│   ├── http_media_url.hpp/.cpp   # Валидация HTTP/HTTPS URL и формирование отображаемого заголовка
│   ├── scrub_throttle.hpp        # Троттлинг перемотки (50 мс) + немедленные Begin/Commit
│   ├── smtc_controller.hpp/.cpp  # WinRT SMTC ABI
│   ├── taskbar_progress.hpp/.cpp # ITaskbarList3
│   ├── thumb_cache.hpp/.cpp      # LRU-кэш BGRA-кадров (shared_ptr)
│   ├── thumb_decoder.hpp/.cpp    # Ленивый libmpv (MPV_RENDER_API_TYPE_SW) для миниатюр
│   ├── thumb_generator.hpp/.cpp  # Поток генерации миниатюр с поколениями кэша
│   ├── thumbnail_request.hpp     # Допустимые пути и интервалы для миниатюр
│   └── win_util.hpp/.cpp         # UTF-8/UTF-16 и current_exe_path()
└── tests/
    ├── extension_background.test.js # Обнаружение и передача потоков
    ├── playlist.cpp              # Очередь и импорт
    ├── media_request.cpp         # Проверка входных данных Bridge
    ├── quality.cpp               # Выбор качества
    ├── ipc_bridge.cpp            # Связь с плеером в Windows
    ├── thumbnail_cache.cpp       # Кэш миниатюр
    └── thumbnails.cpp            # Миниатюры libmpv на видеофикстурах
```

---

## 3. История стадий разработки

| Стадия | Версия | Что сделано |
|---|---|---|
| **Ранние прототипы (MiniPlayer)** | v1–v3 | Win32 + libmpv, плоский «стеклянный» HUD по раннему HTML-макету, превью на таймлайне (FFmpeg/WIC + LRU), логирование `mpv.log`, SMTC, прогресс на панели задач, боковой плейлист, `app.manifest` и ресурсы. |
| **Первый релиз NoxPlayer** | `1.0.0` | Переименование в NoxPlayer, базовая сборка Windows x64 и CI. |
| **Стабилизация и рефакторинг** | `1.1.0` | Поколения кэша миниатюр, безопасная остановка потоков, объединение wake-up libmpv (батч до 128 событий), троттлинг перемотки 50 мс, атомарное сохранение `player.ini`, переработка отката DirectX, разделение `OverlayWindow` и `MainWindow` на модули, E2E-скрипты и проверка обновления. |
| **Сетевое видео по URL** | `1.2.0` | Диалог **«Открыть URL»** (`IDD_OPEN_URL`), валидация `http_media_url`, `tls-verify=yes`, опциональный временный дисковый кэш (`cache-on-disk=yes`, `demuxer-cache-unlink-files=whendone`), логирование `demuxer-cache-state`, E2E-тесты на локальных HTTP/HTTPS серверах. |
| **Kodik/HLS Bridge, настройки и полировка HUD** | **`1.3.0`** | 1. **Мост из браузера:** добавлены `browser_extension/` (MV3) и `src/ipc_bridge.hpp/.cpp` (`--native-host`, `--register-browser <ID>`, Named Pipe `\\.\pipe\MiniPlayerIpc`, `kMsgIpcOpenStream = WM_APP + 6`, `advapi32`).<br>2. **Исправления IPC для Windows:** прямой бинарный ввод/вывод через `GetStdHandle` + `ReadFile`/`WriteFile` (вместо `_setmode`/`std::cin` в `WIN32`-приложении), `chcp 65001 >nul` в `native_host.bat` (поддержка кириллических путей), декодирование `\uXXXX` (в т.ч. суррогатных пар) в JSON, динамический буфер пути `get_exe_path()`.<br>3. **`MpvEngine::load_stream()` и OSD:** передача `referrer`, `user-agent`, `force-media-title`, `http-header-fields` (`Origin`, `Cookie`), сброс в `load_file()`, защита заголовка от перезаписи `media-title`, статус `Буферизация… N%` по `paused-for-cache` / `cache-buffering-state`.<br>4. **Фикс зависания перемотки на HLS (Kodik):** в `mpv.log` обнаружен `[ffmpeg] NULL: non-existing PPS 0 referenced`. Перемотка для `remote_media_` переведена с `absolute+exact` на `absolute+keyframes`; в `mpv.conf` заменён `reconnect_streamed=1` на `reconnect_on_network_error=1`, добавлены `demuxer-seekable-cache=yes` и `hr-seek=no`, снижен `cache-pause-wait=1`, `cache-pause-initial=no`.<br>5. **Окно «Настройки» (`IDD_SETTINGS`):** выбор лимита ОЗУ-буфера (`64 / 256 / 512 / 1024 МБ`, живое применение в `libmpv`), громкость, скорость, дисковый кэш по умолчанию, запуск развёрнутым, «Поверх всех окон», «Автопереключение серии», путь к настройкам и кнопка открытия `mpv.log`.<br>6. **Автопереключение серий:** наблюдение `eof-reached` в `MpvEngine` (корректно работает при `keep-open=yes`), отложенный вызов `on_eof_reached()` после цикла событий.<br>7. **Управление окном:** ресайз за 8 краёв/углов из `OverlayWindow`, режим «Поверх всех окон» (`T`, ПКМ, Настройки), удаление белой шапки и рамки (`WM_NCCALCSIZE`, `WM_NCPAINT`, `WM_NCACTIVATE`, `DWMWA_COLOR_NONE`), фикс кнопки `□` в полноэкранном режиме.<br>8. **Фикс курсора:** `modal_dialog_open_` + `ensure_cursor_visible()` + проверка фокуса (`WM_ACTIVATE`) и положения курсора внутри окна.<br>9. **HUD:** лаконичная верхняя панель (две симметричные капсулы `90×22 DIP` с векторными иконками), стеклянные тултипы на все 13 кнопок, нижняя панель поднята (`kBottomMargin = 100`, `kMenuBottomOffset = 176`), в fullscreen панель таймлайна сужена до 70%.<br>10. **CI/тесты:** обновлены координаты в `scripts/test-windows.ps1` (`ClickUrlButton`: `151`, `SendTimelineMouse`: `100 + 32`); релиз [v1.3.0](https://github.com/evgen8246/NoxPlayer/releases/tag/v1.3.0) прошёл `windows-2022`, `windows-2025` и `publish`. |
| **Запуск и отзывчивость интерфейса** | `1.3.1` | Загрузка libmpv и создание устройства D3D11 в фоновых потоках, отложенная подготовка миниатюр и системных медиакнопок, отрисовка видимых строк плейлиста. Добавлены метки `[startup]` в журнал и измерения времени запуска в Windows CI. |
| **Стартовая страница и диалоги** | `1.4.0` | Возобновление недавних локальных видео, общий стиль настроек и окна URL, сохранение истории между экземплярами. |
| **Фирменное оформление** | `1.4.1` | Новый логотип приложения, установщика и расширения. Автор и версия сборки в настройках. |
| **Компактное окно и ассоциации** | `1.5.0` | «Окно в окне», панель URL возле кнопки, переключатели в диалогах и регистрация видеофайлов в установщике. |
| **Оформление диалогов** | `1.5.1` | Общий тёмный стиль полей, выпадающих списков и строк переключателей в настройках и панели URL. |
| **Управление просмотром** | `1.5.2` | Верхняя панель на всю ширину в развёрнутом и полноэкранном режимах, двойной клик по видео, кнопка плейлиста и устранение повторных показов HUD при неподвижном курсоре. |
| **Конструктор дизайна и аудит** | `1.5.3`–`1.5.5` | Улучшен `design/editor/`, применена тема `noxplayer-theme (7).json` / `(8).json`, убраны рамки строк переключателей, фикс `open_pending_streams()`, `clear_stream_properties()`, выравнены нативные кисти и тёмные выпадающие списки. |
| **Быстрый старт и меню дорожек** | `1.5.6` | Фоновая подготовка D3D11 и логотипа PNG, отложенный запуск `mpv_.begin_init()` после `kMsgGraphicsReady`, автозагрузка всей папки в плейлист, прокручиваемое меню «Аудио и субтитры» с `PushAxisAlignedClip`. |
| **Удаление `ffmpeg.exe` (−93 МБ)** | `1.5.7` | Миниатюры локальных видео переведены на ленивый `libmpv` (`vo=libmpv`, `MPV_RENDER_API_TYPE_SW`); `ffmpeg.exe` убран из `dist/`, портативного ZIP и установщика. |
| **Рефакторинг импорта и IPC** | `1.5.8` | Фоновый обход папки перенесён в `ImportWorker`, объединение очереди потоков IPC, переиспользование `read_exact()`/`write_exact()` и `win_util.hpp`, `persist_current_media()`, `to_dip()`. |
| **Оптимизация рендера HUD** | `1.5.9` | Пропуск лишних `render()` на `WM_MOUSEMOVE` / `WM_MOUSELEAVE` (`hover_target_id()`), кэширование `IDWriteTextLayout` для времени, подписи превью и тултипов. |
| **Расширение в установщике** | `1.6.0` | `NoxPlayer Bridge` v1.1.0 (`chrome.storage.session`, фильтр `webRequest`, логотип приложения) и автоматический установщик `browser_extension/install.bat` встроены в `installer.iss`. |
| **Авто-мини-окно и громкость** | `1.6.1` | Мини-окно при перекрытии ≥ 70% (`DWMWA_EXTENDED_FRAME_BOUNDS` + `CombineRgn`) или сворачивании во время воспроизведения; компактная мини-панель (`×`, скорость, громкость, `⤢`), ползунок громкости при наведении, выравнивание попапов над кнопками и строгая прозрачность диалогов (`54%` / `22%`). |
| **Архитектурный рефакторинг** | **`1.6.2`** | Вынесен `src/main_window_layout.cpp` (−274 строки в `main_window.cpp`), унифицированы `enter_auto_pip()` / `exit_pip()`, добавлены `current_exe_path()` и `OverlayWindow::hud_glass()`, удалены мёртвые константы `kMenuBottomOffset` и `kAvMenuHeight`. |
| **Импорт и оконные режимы** | **`1.6.3`** | Подготовка плейлиста в фоновом потоке, отдельный разбор запросов браузера, исправления мини-окна, полноэкранного режима и выбора файла. |
| **Открытие файлов из Проводника** | `1.6.4` | Передача файлов работающему плееру, сохранение положения окна и отменяемое ожидание клиента Named Pipe. |
| Браузер и масштабирование | `1.6.5–1.6.6` | Выбор браузера, ZIP расширения и апскейлер Anime4K. |
| Качество видео | `1.6.7–1.6.9` | Определение потока по Content-Type, выбор качества, единый источник версии плеера в CMake. |
| Окно и таймлайн | `1.6.10–1.6.11` | Исправления изменения размеров окна, компактная панель, показ закэшированных участков Bridge и фильтрация повторов в очереди. |
| Мини-плеер | `1.6.12` | Перетаскивание за видео и скрытие HUD при сворачивании. |
| Воспроизведение из браузера | `1.6.13` | Подтверждение запуска потока перед паузой во вкладке, возврат при ошибке выбора качества и отмена импорта. |
| Обновление плеера | `1.6.14` | Проверка выпуска из настроек, подтверждение, проверка SHA‑256 и установка в прежнюю папку. |
| Установка Bridge | `1.6.15` | Один выбор в мастере плеера, открытие вкладки расширений и поиск ID в профилях выбранного браузера. |

| Настройки и обновление | `1.6.16` | Компактные настройки, обязательный дисковый кэш URL, проверка обновлений без терминала. |
| Окно и мини-плеер | `1.6.17` | Оконный запуск, минимальный размер, адаптивная стартовая страница, восстановление видео под HUD, стилизованный индикатор загрузки. |
| Обновление в настройках | `1.6.18` | Статус, подтверждение и ошибки в диалоге. Итог установки сохраняется, если диалог закрылся. |
| Карточки и блики | `1.6.19` | Реальные кадры из файлов в истории и блики при наведении на кнопки. |

Подробности по версиям собраны в [истории изменений](../RELEASE_NOTES.md).

---

## 4. Сборка, проверки и выпуск

### Локальная сборка (Windows x64)
Нужны: Visual Studio 2022 Build Tools (`VCTools` + Windows SDK), CMake 3.24+, 7-Zip в `PATH` (для установщика — Inno Setup 6, для `scripts/test-windows.ps1` — PowerShell 7 / `pwsh`).

```cmd
:: Из x64 Native Tools Command Prompt в корне репозитория
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/setup-libmpv.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/setup-vulkan-loader.ps1
build_release.bat
ctest --test-dir build-release -C Release --output-on-failure
```

### E2E и релиз
- `scripts/test-windows.ps1` использует C# 7-синтаксис в `Add-Type` (`out Rect rect`), поэтому запускается **через PowerShell 7 (`pwsh`)**, а не Windows PowerShell 5.1.
- Тег формата `vX.Y.Z` автоматически запускает `.github/workflows/windows.yml`: сборка на `windows-2022` и `windows-2025`, core-тесты, Inno Setup, портативный ZIP, smoke-тесты, чистая установка/удаление, проверка отдельного установщика Bridge и обновления с `1.1.0` и `1.6.14`, `SHA256SUMS.txt` и публикация релиза.

---

## 5. Проверки для дальнейших изменений

Настройки и панель URL используют общий тёмный стиль. Для управления окном проверьте обычный, развёрнутый, полноэкранный и компактный режимы. При изменении геометрии HUD сверяйте координаты в `scripts/test-windows.ps1`.

Расширение отображается как NoxPlayer Bridge. Идентификаторы IPC сохранены для совместимости с зарегистрированным расширением. При изменении моста проверьте регистрацию и передачу потока в Google Chrome и Яндекс Браузере. Проверку штатной регистрации Яндекс Браузера на чистой Windows отслеживаем в [списке отложенных проверок](deferred-checks.md).
