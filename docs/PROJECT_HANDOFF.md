# NoxPlayer — описание проекта, история стадий и handoff для разработки

> **Актуальная версия:** `1.5.2` ([релиз v1.5.2](https://github.com/evgen8246/NoxPlayer/releases/tag/v1.5.2))<br>
> **Репозиторий:** https://github.com/evgen8246/NoxPlayer  
> **Назначение документа:** полная техническая точка входа для любого разработчика или AI-агента, продолжающего работу над NoxPlayer без контекста прошлых сессий.

---

## 1. Общее описание и стек

**NoxPlayer** (ранее **MiniPlayer**) — нативный минималистичный видеоплеер для **Windows x64** с безрамочным окном, кастомным плоским «стеклянным» HUD-оверлеем и встроенным мостом для воспроизведения HLS/DASH-потоков из браузера (в первую очередь **Kodik**).

- **Язык и стандарт:** C++20, MSVC (`/W4 /permissive- /utf-8 /EHsc`), CMake 3.24+
- **Видеодвижок:** `libmpv` (`libmpv-2.dll`, LGPL-сборка из `zhongfly/mpv-winbuild`) + `ffmpeg.exe` (для миниатюр локальных файлов) + `vulkan-1.dll` (собирается из исходников Khronos)
- **Окно и UI:**
  - `MainWindow` — `WS_POPUP | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU`, без системной шапки/рамки (`WM_NCCALCSIZE`, `WM_NCPAINT`, `WM_NCACTIVATE`, `DWMWA_USE_IMMERSIVE_DARK_MODE`, `DWMWA_COLOR_NONE`).
  - `OverlayWindow` — отдельное owned-окно с Direct3D 11 + Direct2D 1.1 + DirectComposition + DirectWrite (`WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TOOLWINDOW`).
- **Интеграции Windows:** SMTC (системные медиакнопки через WinRT ABI), прогресс на панели задач (`ITaskbarList3`), Native Messaging host (HKCU Chrome/Edge) + Named Pipe (`\\.\pipe\MiniPlayerIpc`).
- **Хранилище данных:** `%APPDATA%\MiniPlayer\` (имя каталога сохранено для совместимости; переопределяется абсолютным путём в `NOXPLAYER_CONFIG_DIR`).
- **Установщик и CI:** Inno Setup 6 (`installer.iss`), GitHub Actions (`.github/workflows/windows.yml` на `windows-2022` и `windows-2025`).

### Жёсткие архитектурные и визуальные правила
1. **Стиль стекла HUD:** только плоские кэшированные `ID2D1SolidColorBrush` — **без диагональных бликов и без градиентных ободков**.
2. **Не парсить Kodik в C++:** ссылки обфусцируются и живут ограниченное время. Перехват `.m3u8`/`.mpd` + заголовков (`Referer`, `Origin`, `User-Agent`, `Cookie`) выполняется в браузерном расширении MV3 через `chrome.webRequest.onBeforeSendHeaders` со `["requestHeaders", "extraHeaders"]`.
3. **Сброс заголовков на локальных файлах:** `MpvEngine::load_file()` обязан очищать `referrer`, `user-agent`, `http-header-fields` и `force-media-title`, чтобы они не протекали из предыдущего сетевого потока.
4. **Миниатюры (`ThumbGenerator`):** для сетевых URL (содержащих `://`) запуск `ffmpeg.exe` отключён.
5. **Автоскрытие курсора:** `ShowCursor(FALSE)` действует на весь поток Win32 — нельзя скрывать курсор при открытых диалогах/меню, потере фокуса или выходе курсора за пределы окна плеера.
6. **Безрамочный ресайз:** прозрачный `OverlayWindow` перехватывает ввод, поэтому ресайз за 8 краёв/углов (`8 DIP`) реализован через `hit_test_resize_border()` + `WM_SETCURSOR` + `SendMessageW(owner_hwnd_, WM_NCLBUTTONDOWN, hit, 0)`.
7. **Пакетные тесты координат:** при любом изменении расположения элементов HUD в `src/overlay_draw.cpp` / `overlay_window.hpp` необходимо синхронно обновлять координаты кликов в `scripts/test-windows.ps1` (`ClickUrlButton`, `SendTimelineMouse`).

---

## 2. Карта проекта и направление зависимостей

```text
NoxPlayer/
├── CMakeLists.txt                # Проект CMake (v1.5.2), переносимые тесты + NoxPlayer WIN32
├── build_release.bat             # Сборка Release x64 и упаковка dist/
├── installer.iss                 # Inno Setup 6 установщик (out_installer/)
├── mpv.conf                      # Базовый конфиг libmpv + HLS/RAM-буфер + reconnect
├── README.md                     # Пользовательское руководство
├── RELEASE_NOTES.md              # Заметки к текущему релизу (1.5.2)
├── HANDOFF_FULL.md               # Исторический handoff MiniPlayer v3
├── .github/workflows/windows.yml # CI: windows-2022, windows-2025, publish по тегу vX.Y.Z
├── browser_extension/            # Расширение Chrome/Edge (Manifest V3)
│   ├── manifest.json             # permissions: webRequest, tabs, scripting, nativeMessaging
│   ├── background.js             # Перехват .m3u8/.mpd по всем фреймам, автопауза, sendNativeMessage
│   ├── popup.html / popup.js     # UI списка найденных потоков
│   └── README.md                 # Установка и регистрация расширения
├── docs/
│   ├── development.md            # Инструкция по сборке, тестам и выпуску
│   ├── refactoring.md            # Разбор рефакторинга после 1.0.0
│   └── PROJECT_HANDOFF.md        # Этот документ
├── resources/
│   ├── app.ico, app.manifest     # Иконка (16–256 px), PerMonitorV2, longPathAware, version 1.5.2.0
│   ├── NoxPlayer.rc, resource.h  # VS_VERSION_INFO, IDD_OPEN_URL, IDD_SETTINGS
├── scripts/
│   ├── setup-libmpv.ps1          # Загрузка проверенных по SHA-256 libmpv + FFmpeg, генерация mpv.lib
│   ├── setup-vulkan-loader.ps1   # Сборка Vulkan Loader из исходников
│   ├── measure-startup.ps1       # Замеры отклика окна и начала воспроизведения
│   ├── test-windows.ps1          # E2E-проверки на PowerShell 7 (плейлист, скраб, миниатюры, HTTP/HTTPS URL)
│   └── test-installer.ps1        # Проверка чистой установки, удаления и обновления с 1.1.0
├── src/
│   ├── main.cpp                  # wWinMain: CLI-флаги --native-host и --register-browser <ID>
│   ├── app_config.hpp/.cpp       # Загрузка/атомарное сохранение player.ini (вкл. ram_cache_mb, auto_next, always_on_top)
│   ├── player_settings.hpp/.cpp  # Переносимый разбор и запись настроек
│   ├── playback_options.hpp      # Лимиты и пресеты буфера, скорости, громкости, масштаба
│   ├── playback_format.hpp/.cpp  # Форматирование времени, скорости и перемотки
│   ├── ipc_bridge.hpp/.cpp       # Native Messaging (Win32 ReadFile/WriteFile, UTF-8/Unicode JSON) + Named Pipe
│   ├── main_window.hpp/.cpp      # Главное окно, цикл сообщений, режим окна и автоскрытие курсора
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
│   ├── overlay_draw.cpp          # Геометрия HUD, компактная верхняя панель, капсулы, тултипы, OSD
│   ├── overlay_menus.cpp         # Всплывающие меню и панель плейлиста
│   ├── playlist_viewport.hpp     # Диапазон видимых строк и координаты выбора
│   ├── overlay_input.cpp         # Ввод мыши, скраббинг, ресайз за 8 краёв/углов окна
│   ├── media_import.hpp/.cpp     # Фоновое сканирование папок с отменой
│   ├── media_inputs.hpp/.cpp     # Фильтрация расширений, натуральная сортировка
│   ├── playlist_model.hpp/.cpp   # Очередь воспроизведения
│   ├── http_media_url.hpp/.cpp   # Валидация HTTP/HTTPS URL и формирование отображаемого заголовка
│   ├── scrub_throttle.hpp        # Троттлинг перемотки (50 мс) + немедленные Begin/Commit
│   ├── smtc_controller.hpp/.cpp  # WinRT SMTC ABI
│   ├── taskbar_progress.hpp/.cpp # ITaskbarList3
│   ├── thumb_cache.hpp/.cpp      # LRU-кэш BGRA-кадров (shared_ptr)
│   ├── thumb_decoder.hpp/.cpp    # FFmpeg подпроцесс + WIC декодирование PNG
│   ├── thumb_generator.hpp/.cpp  # Поток генерации миниатюр с поколениями кэша
│   ├── thumbnail_request.hpp     # Допустимые пути и интервалы для миниатюр
│   └── win_util.hpp/.cpp         # UTF-8/UTF-16
└── tests/
    ├── playlist.cpp              # Переносимый тест очереди и импорта
    ├── scrub_throttle.cpp        # Переносимый тест троттлинга перемотки
    ├── http_media_url.cpp        # Переносимый тест валидации URL
    ├── playback.cpp              # Конец файла, буферизация и позиция
    ├── settings.cpp              # Настройки, пресеты и отображение времени
    ├── thumbnail_cache.cpp       # LRU, интервалы и запрет сетевых превью
    └── thumbnails.cpp            # Windows-тест FFmpeg/WIC и сброса кэша
```

---

## 3. История стадий разработки

| Стадия | Версия | Что сделано |
|---|---|---|
| **Ранние прототипы (MiniPlayer)** | v1–v3 | Win32 + libmpv, плоский «стеклянный» HUD по макету `design/ui_mockup.html`, превью на таймлайне (FFmpeg/WIC + LRU), логирование `mpv.log`, SMTC, прогресс на панели задач, боковой плейлист, `app.manifest` и ресурсы. Подробнее — в [HANDOFF_FULL.md](../HANDOFF_FULL.md). |
| **Первый релиз NoxPlayer** | `1.0.0` | Переименование в NoxPlayer, базовая сборка Windows x64 и CI. |
| **Стабилизация и рефакторинг** | `1.1.0` | Поколения кэша миниатюр, безопасная остановка потоков, объединение wake-up libmpv (батч до 128 событий), троттлинг перемотки 50 мс, атомарное сохранение `player.ini`, переработка отката DirectX, разделение `OverlayWindow` и `MainWindow` на модули, E2E-скрипты и проверка обновления. Подробнее — в [refactoring.md](refactoring.md). |
| **Сетевое видео по URL** | `1.2.0` | Диалог **«Открыть URL»** (`IDD_OPEN_URL`), валидация `http_media_url`, `tls-verify=yes`, опциональный временный дисковый кэш (`cache-on-disk=yes`, `demuxer-cache-unlink-files=whendone`), логирование `demuxer-cache-state`, E2E-тесты на локальных HTTP/HTTPS серверах. |
| **Kodik/HLS Bridge, настройки и полировка HUD** | **`1.3.0`** | 1. **Мост из браузера:** добавлены `browser_extension/` (MV3) и `src/ipc_bridge.hpp/.cpp` (`--native-host`, `--register-browser <ID>`, Named Pipe `\\.\pipe\MiniPlayerIpc`, `kMsgIpcOpenStream = WM_APP + 6`, `advapi32`).<br>2. **Исправления IPC для Windows:** прямой бинарный ввод/вывод через `GetStdHandle` + `ReadFile`/`WriteFile` (вместо `_setmode`/`std::cin` в `WIN32`-приложении), `chcp 65001 >nul` в `native_host.bat` (поддержка кириллических путей), декодирование `\uXXXX` (в т.ч. суррогатных пар) в JSON, динамический буфер пути `get_exe_path()`.<br>3. **`MpvEngine::load_stream()` и OSD:** передача `referrer`, `user-agent`, `force-media-title`, `http-header-fields` (`Origin`, `Cookie`), сброс в `load_file()`, защита заголовка от перезаписи `media-title`, статус `Буферизация… N%` по `paused-for-cache` / `cache-buffering-state`.<br>4. **Фикс зависания перемотки на HLS (Kodik):** в `mpv.log` обнаружен `[ffmpeg] NULL: non-existing PPS 0 referenced`. Перемотка для `remote_media_` переведена с `absolute+exact` на `absolute+keyframes`; в `mpv.conf` заменён `reconnect_streamed=1` на `reconnect_on_network_error=1`, добавлены `demuxer-seekable-cache=yes` и `hr-seek=no`, снижен `cache-pause-wait=1`, `cache-pause-initial=no`.<br>5. **Окно «Настройки» (`IDD_SETTINGS`):** выбор лимита ОЗУ-буфера (`64 / 256 / 512 / 1024 МБ`, живое применение в `libmpv`), громкость, скорость, дисковый кэш по умолчанию, запуск развёрнутым, «Поверх всех окон», «Автопереключение серии», путь к настройкам и кнопка открытия `mpv.log`.<br>6. **Автопереключение серий:** наблюдение `eof-reached` в `MpvEngine` (корректно работает при `keep-open=yes`), отложенный вызов `on_eof_reached()` после цикла событий.<br>7. **Управление окном:** ресайз за 8 краёв/углов из `OverlayWindow`, режим «Поверх всех окон» (`T`, ПКМ, Настройки), удаление белой шапки и рамки (`WM_NCCALCSIZE`, `WM_NCPAINT`, `WM_NCACTIVATE`, `DWMWA_COLOR_NONE`), фикс кнопки `□` в полноэкранном режиме.<br>8. **Фикс курсора:** `modal_dialog_open_` + `ensure_cursor_visible()` + проверка фокуса (`WM_ACTIVATE`) и положения курсора внутри окна.<br>9. **HUD:** лаконичная верхняя панель (две симметричные капсулы `90×22 DIP` с векторными иконками), стеклянные тултипы на все 13 кнопок, нижняя панель поднята (`kBottomMargin = 100`, `kMenuBottomOffset = 176`), в fullscreen панель таймлайна сужена до 70%.<br>10. **CI/тесты:** обновлены координаты в `scripts/test-windows.ps1` (`ClickUrlButton`: `151`, `SendTimelineMouse`: `100 + 32`); релиз [v1.3.0](https://github.com/evgen8246/NoxPlayer/releases/tag/v1.3.0) прошёл `windows-2022`, `windows-2025` и `publish`. |
| **Запуск и отзывчивость интерфейса** | `1.3.1` | Загрузка libmpv и создание устройства D3D11 в фоновых потоках, отложенная подготовка миниатюр и системных медиакнопок, отрисовка видимых строк плейлиста. Добавлены метки `[startup]` в журнал и измерения времени запуска в Windows CI. |
| **Стартовая страница и диалоги** | `1.4.0` | Возобновление недавних локальных видео, общий стиль настроек и окна URL, сохранение истории между экземплярами. |
| **Фирменное оформление** | `1.4.1` | Новый логотип приложения, установщика и расширения. Автор и версия сборки в настройках. |
| **Компактное окно и ассоциации** | `1.5.0` | «Окно в окне», панель URL возле кнопки, переключатели в диалогах и регистрация видеофайлов в установщике. |
| **Оформление диалогов** | `1.5.1` | Общий тёмный стиль полей, выпадающих списков и строк переключателей в настройках и панели URL. |
| **Управление просмотром** | `1.5.2` | Верхняя панель на всю ширину в развёрнутом и полноэкранном режимах, двойной клик по видео, кнопка плейлиста и устранение повторных показов HUD при неподвижном курсоре. |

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
- Тег формата `vX.Y.Z` автоматически запускает `.github/workflows/windows.yml`: сборка на `windows-2022` и `windows-2025`, core-тесты, Inno Setup, портативный ZIP, smoke-тесты, чистая установка/удаление, тест обновления с `1.1.0`, `SHA256SUMS.txt` и публикация релиза.

---

## 5. Над чем продолжить работу (при передаче другому агенту)

### Приоритет 1 — UX и визуальные улучшения
1. **Плавный fade-переход для полноэкранного режима:**
   - Покадровый `SetWindowPos` дёргается, потому что синхронно пересоздаются два swap chain (`libmpv` D3D11 + `OverlayWindow` DXGI).
   - Рабочее решение на 60 FPS: плавно затухать (`fade-out` ~80 мс), выполнить **одно** переключение размера/стиля, затем плавно проявляться (`fade-in` ~120 мс).
   - Дополнительно: плавное появление/скрытие самого HUD при движении мыши вместо резкого переключения.
2. **Обновление оформления `IDD_SETTINGS` / `IDD_OPEN_URL`:** сейчас используются стандартные светлые диалоги Win32 — можно перевести их на тёмный стиль DWM или кастомную панель в стиле HUD.
3. **Кнопка/индикатор режима «Поверх всех окон»** в HUD (при желании) и/или слайдер громкости внутри попапа звука.
4. **Интерактивные тултипы с задержкой:** сейчас тултип появляется мгновенно при наведении; можно добавить лёгкую задержку ~250–350 мс.

### Приоритет 2 — Расширение браузера и Kodik / HLS Bridge
1. **Ребрендинг идентификаторов расширения** с `MiniPlayer` на `NoxPlayer` (по желанию — потребует перерегистрации `--register-browser`): название в `manifest.json`, `popup.html`, тексты, а при необходимости `com.noxplayer.bridge` и `\\.\pipe\NoxPlayerIpc` (сохранив обратную совместимость или миграцию).
2. **Иконки расширения** (`16×16`, `48×48`, `128×128`) в `browser_extension/manifest.json`.
3. **Умная сортировка/фильтрация потоков в `popup.js`:** группировка по качеству (`1080p` / `720p` / `Master`), отображение домена источника и кнопка «Открыть и запомнить».
4. **Очередь/автообновление серий из Kodik** (опционально) — проверка, можно ли аккуратно передавать следующую серию из вкладки браузера, если она уже загружена.
5. **Автоматический тест IPC-моста** в `tests/` (юнит-тест `parse_request_json`, включая `\uXXXX`, суррогатные пары, `null`, спецсимволы и длинные URL) + smoke-проверка `--register-browser` / `--native-host` в CI.

### Приоритет 3 — Стабильность, рефакторинг и CI
1. **Единый источник координат HUD:** вынести константы геометрии кнопок и таймлайна так, чтобы `scripts/test-windows.ps1` не приходилось править вручную при каждом изменении дизайна (например, режим самодиагностики или чтение геометрии из окна).
2. **Обновить GitHub Actions до Node 24:** в логах CI висит предупреждение о скором устаревании Node 20 для `actions/checkout@v4`, `actions/upload-artifact@v4`, `actions/download-artifact@v4`.
3. **Опционально — тест обновления с `1.2.0`/`1.3.0`** в `.github/workflows/windows.yml` (сейчас проверяется обновление с `1.1.0`).
4. **Холодный старт `thumbnails-test.exe`:** при первом запуске на чистой системе Windows Defender может задержать первый вызов `ffmpeg.exe` дольше 8 с — имеет смысл увеличить ожидание в `tests/thumbnails.cpp` или добавить прогрев.
5. **Проверка `scripts/test-windows.ps1`:** при желании перевести `out Rect rect` на синтаксис C# 5 (`Rect rect; GetWindowRect(..., out rect)`), чтобы скрипт работал и в стандартном Windows PowerShell 5.1.
6. **Code signing (Authenticode):** сейчас релизные бинарники без подписи, из-за чего SmartScreen может показывать предупреждение.
