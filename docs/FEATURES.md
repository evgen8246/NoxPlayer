# NoxPlayer — реестр всех реализованных функций

> **Актуальная версия:** `1.6.22` · **Расширение:** `NoxPlayer Bridge 1.3.8` (Manifest V3)
> **Назначение файла:** единая карта возможностей проекта для быстрого и глубокого погружения разработчиков и AI-агентов.

---

## 1. Воспроизведение и видеодвижок (`libmpv`)

| Функция | Реализация | Примечания |
|---|---|---|
| Локальные видеофайлы и папки | [mpv_engine.cpp](../src/mpv_engine.cpp), [main_window_playback.cpp](../src/main_window_playback.cpp), [playback_controller.cpp](../src/playback_controller.cpp), [playlist_import.cpp](../src/playlist_import.cpp) | При открытии одного файла соседние видео из папки автоматически подгружаются в очередь в фоновом потоке (натуральная сортировка: `2` перед `10`). Расширения: MP4, MKV, AVI, MOV, WebM, TS, M4V, MPG, MPEG, M2TS, WMV, FLV, OGV, VOB. |
| Прямые HTTP/HTTPS-ссылки | [main_window_url.cpp](../src/main_window_url.cpp), [http_media_url.cpp](../src/http_media_url.cpp) | Стеклянный диалог `IDD_OPEN_URL`. Валидация URL, всегда включён временный дисковый кэш (`stream_cache/`), удаление кэша при закрытии/смене видео. |
| Потоки из браузера (HLS/DASH/MP4/WebM) | [ipc_bridge.cpp](../src/ipc_bridge.cpp), [media_request.cpp](../src/media_request.cpp), [mpv_engine.cpp](../src/mpv_engine.cpp) | Принимает URL, `title`, `referer`, `origin`, `user_agent`, `cookie` и список вариантов качества через Named Pipe `\\.\pipe\MiniPlayerIpc`. На локальных файлах заголовки обязательно сбрасываются. |
| Буферизация сетевых потоков в ОЗУ | [mpv_commands.cpp](../src/mpv_commands.cpp), [playback_options.hpp](../src/playback_options.hpp), [main_window_settings.cpp](../src/main_window_settings.cpp) | Пресеты в настройках: `64 МБ`, `256 МБ`, `512 МБ`, `1 ГБ`. `demuxer-seekable-cache=yes`, перемотка по ключевым кадрам (`absolute+keyframes`). |
| Выбор качества видео | [quality.hpp](../src/quality.hpp), [quality.cpp](../src/quality.cpp), [overlay_menus.cpp](../src/overlay_menus.cpp) | В меню «аудио и субтитры»: выбор из адаптивного HLS-плейлиста или из нескольких вариантов ссылок, переданных **NoxPlayer Bridge**. |
| Дорожки аудио и субтитры | [mpv_metadata.cpp](../src/mpv_metadata.cpp), [overlay_menus.cpp](../src/overlay_menus.cpp), [main_window_commands.cpp](../src/main_window_commands.cpp) | Переключение аудиодорожек и субтитров из HUD (с прокруткой и обрезкой длинных списков), загрузка внешнего файла субтитров. |
| Скорость воспроизведения и масштаб | [overlay_menus.cpp](../src/overlay_menus.cpp), [main_window_commands.cpp](../src/main_window_commands.cpp) | Скорость в HUD, зум (`Ctrl + колесо`), сброс. |
| Главы и перемотка | [mpv_commands.cpp](../src/mpv_commands.cpp), [scrub_throttle.hpp](../src/scrub_throttle.hpp) | `← / →` (±5 сек), `Ctrl + ← / →` (по главам), троттлинг скраббинга на шкале времени. |
| Быстрый холодный старт | [startup_clock.hpp](../src/startup_clock.hpp), [mpv_startup.cpp](../src/mpv_startup.cpp), [scripts/measure-startup.ps1](../scripts/measure-startup.ps1) | Фоновая загрузка `libmpv-2.dll` и инициализация `libmpv` после показа окна. |

## 2. GPU-апскейлер в реальном времени (Anime4K v4.0.1 GLSL)

| Функция | Реализация | Примечания |
|---|---|---|
| Набор GLSL-шейдеров | `shaders/` (~363 КБ, MIT) | Работает на любой видеокарте (NVIDIA / AMD / Intel) как на локальных файлах, так и на потоках из браузера (`NoxPlayer Bridge`). |
| Кнопка `AI` на нижней панели | [overlay_draw.cpp](../src/overlay_draw.cpp), [overlay_menus.cpp](../src/overlay_menus.cpp), [overlay_input.cpp](../src/overlay_input.cpp) | 5 режимов: **Выкл. / Быстро / Баланс / Качество / Максимум**. Переключение `glsl-shaders` на лету без перезапуска видео. |
| Сохранение режима | [player_settings.cpp](../src/player_settings.cpp), [app_config.cpp](../src/app_config.cpp) | Ключ `upscaler=0..4` в `player.ini`. |

## 3. Интерфейс (Win32 + Direct3D 11 / Direct2D 1.1 / DirectComposition)

| Функция | Реализация | Примечания |
|---|---|---|
| Безрамочное окно и ресайз | [main_window.cpp](../src/main_window.cpp), [main_window_layout.cpp](../src/main_window_layout.cpp), [window_modes.cpp](../src/window_modes.cpp), [overlay_input.cpp](../src/overlay_input.cpp) | Запуск в обычном окне. Минимальный размер 800 × 500 DIP, у мини-плеера — 420 × 200 DIP. Размер меняется за края и углы. |
| Стеклянный HUD-оверлей | [overlay_glass.cpp](../src/overlay_glass.cpp), [backdrop_capture.cpp](../src/backdrop_capture.cpp), [overlay_graphics.cpp](../src/overlay_graphics.cpp), [overlay_draw.cpp](../src/overlay_draw.cpp), [design_theme.hpp](../src/design_theme.hpp), [hud_layout.cpp](../src/hud_layout.cpp) | Отдельное owned-окно (`WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED | WS_EX_TOOLWINDOW`). Кэшированные кисти и `IDWriteTextLayout`, пропуск лишних `render()` на `WM_MOUSEMOVE`. Живое размытие видео под стеклом на Windows 11. |
| Стартовая страница «Продолжить просмотр» | [overlay_home.cpp](../src/overlay_home.cpp), [home_frame_loader.cpp](../src/home_frame_loader.cpp), [recent.cpp](../src/recent.cpp) | До 4 незаконченных локальных видео. В фоне загружается кадр каждого файла рядом с сохранённой позицией. Карточки показывают прогресс и оставшееся время (`%APPDATA%\MiniPlayer\recent.txt`). Сетевые URL не сохраняются. |
| Блик при наведении | [overlay_draw.cpp](../src/overlay_draw.cpp), [overlay_home.cpp](../src/overlay_home.cpp) | Кнопки открытия файла и ссылки на стартовой странице, кнопки верхней панели. |
| Плейлист (боковая панель) | [overlay_menus.cpp](../src/overlay_menus.cpp), [playlist_model.cpp](../src/playlist_model.cpp), [playlist_viewport.hpp](../src/playlist_viewport.hpp) | Автопереключение на следующую серию (включается/выключается в настройках), виртуализированный список видимых строк. |
| Ручное мини-окно (PiP) | [window_modes.cpp](../src/window_modes.cpp), [main_window_commands.cpp](../src/main_window_commands.cpp) | Клавиша `I` переключает режим. При выходе через `Esc` восстанавливается прежнее положение окна. |
| Автоматическое мини-окно (PiP) | [main_window_layout.cpp](../src/main_window_layout.cpp), [window_modes.cpp](../src/window_modes.cpp), [overlay_draw.cpp](../src/overlay_draw.cpp) | При включённой настройке открывается при перекрытии окна другими окнами ≥ 70% (`DWMWA_EXTENDED_FRAME_BOUNDS` + `CombineRgn`) или при сворачивании во время воспроизведения. Скрытая верхняя панель, кнопка `×` без мерцания, компактный HUD с кнопкой скорости и вертикальным слайдером громкости при наведении (0–150%). Если стороннее окно попадает между видео и HUD, порядок окон восстанавливается без перехвата фокуса. |
| Миниатюры на шкале времени | [thumb_decoder.cpp](../src/thumb_decoder.cpp), [thumb_generator.cpp](../src/thumb_generator.cpp), [thumb_cache.cpp](../src/thumb_cache.cpp) | Встроенный `libmpv` (`vo=libmpv`, `MPV_RENDER_API_TYPE_SW`), без `ffmpeg.exe`. Для сетевых URL отключены. |
| Громкость | [volume_popover.hpp](../src/volume_popover.hpp), [playback_controller.cpp](../src/playback_controller.cpp), [main_window_commands.cpp](../src/main_window_commands.cpp) | Ползунок 0–150% в плеере и мини-окне. Колесо меняет уровень на 5 процентных пунктов, сохраняя отключение звука. Щелчок по динамику или `M` переключает звук. |
| Всплывающие меню и тултипы | [overlay_menus.cpp](../src/overlay_menus.cpp), [overlay_draw.cpp](../src/overlay_draw.cpp) | Стеклянные меню (скорость, аудио/субтитры, качество, `AI`) с привязкой к капсуле нижней панели, тултипы на всех кнопках HUD. |
| Диалог настроек | [main_window_settings.cpp](../src/main_window_settings.cpp), [window_appearance.cpp](../src/window_appearance.cpp) | Стеклянный диалог `IDD_SETTINGS` с настройками: буфер ОЗУ, автопереключение, мини-окно при переключении, окно в окне, проверка обновлений с индикатором загрузки, путь к `mpv.log`. |
| Конструктор дизайна | `design/editor/` | Интерактивный HTML/JS редактор темы (`theme.js` ↔ `src/design_theme.hpp`). |

## 4. Интеграция с Windows и браузером

| Функция | Реализация | Примечания |
|---|---|---|
| Один экземпляр + передача файлов | [single_instance.cpp](../src/single_instance.cpp), [launch_inputs.cpp](../src/launch_inputs.cpp) | Файлы из Проводника открываются в уже работающем плеере с тем же каталогом настроек. |
| Обновление плеера | [main_window_settings.cpp](../src/main_window_settings.cpp), [update_helper.cpp](../src/update_helper.cpp), [update-player.ps1](../scripts/update-player.ps1), [installer.iss](../installer.iss) | В установленной версии выберите «Настройки → Проверить обновления». Результат и ошибки видны прямо в настройках. При наличии новой версии выберите «Скачать и установить» или «Позже». После подтверждения плеер скачивает установщик из GitHub Releases, сверяет SHA-256 и обновляет файлы в текущей папке. Windows может запросить права администратора. |
| SMTC (системные медиакнопки) | [smtc_controller.cpp](../src/smtc_controller.cpp) | Управление воспроизведением с клавиатуры и оверлея Windows через WinRT ABI. |
| Прогресс на панели задач | [taskbar_progress.cpp](../src/taskbar_progress.cpp) | `ITaskbarList3`: прогресс и состояние (воспроизведение / пауза). |
| Native Messaging + регистрация браузера | [browser_registration.cpp](../src/browser_registration.cpp), [ipc_bridge.cpp](../src/ipc_bridge.cpp), [main.cpp](../src/main.cpp) | `--native-host` запускает обмен с браузером. `--register-browser <ID>` создаёт native_host.json и native_host.bat для Chrome и Edge. `--register-chrome-store <ID>` регистрирует native_host_chrome.json с прямым запуском EXE в Chrome. Обе регистрации используют HKCU. |
| Расширение `NoxPlayer Bridge 1.3.8` | [browser_extension/background.js](../browser_extension/background.js), [manifest.json](../browser_extension/manifest.json), [popup.js](../browser_extension/popup.js) | MV3, перехват `.m3u8`/`.mpd`/`.mp4`/`.webm` и ответов по `Content-Type` (`onHeadersReceived`), включая вложенные `iframe` (Kodik, Yummy и др.). Показывает до 24 источников на вкладку и домен плеера. Сохраняет `Referer`/`Origin`/`User-Agent`/`Cookie`, отсеивает типовые сегменты, включая `init.mp4` и `part1.mp4`. Передаёт варианты качества по пути и параметрам `quality`, `height`, `resolution`. После подтверждения запуска пытается приостановить выбранное видео. [Примеры и ограничения](../browser_extension/README.md). |
| Настройка Bridge | [Установщик плеера](../installer.iss), [отдельный установщик](../installer-bridge.iss), [помощник](../browser_extension/install.ps1) | В мастере плеера выбор доступен до установки, в отдельном мастере — на последней странице. Помощник открывает страницу расширений Chrome или Яндекс Браузера, ищет ID до двух минут после запроса загрузки и регистрирует Native Messaging. [Первое подключение](../browser_extension/README.md) требует подтверждения в браузере. |

## 5. Хранилище конфигурации (`%APPDATA%\MiniPlayer\` или `NOXPLAYER_CONFIG_DIR`)

| Файл / папка | Назначение |
|---|---|
| `player.ini` | Окно, громкость, скорость, буфер ОЗУ, `upscaler`, автопереключение, `always_on_top` (мини-окно при переключении). |
| `watch_later/` | Позиции для продолжения просмотра (`libmpv`). |
| `recent.txt` | История незаконченных локальных видео (до 4 карточек на старте). |
| `update-result.ini` | Результат подтверждённой установки при закрытых настройках. Читается при следующем открытии настроек. |
| `stream_cache/` | Временные файлы дискового кэша URL. |
| `native_host_chrome.json`, `native_host.json`, `native_host.bat` | Регистрация Native Messaging host (`com.miniplayer.bridge`). |
| `mpv.log`, `mpv.log.old` | Текущий и предыдущий журналы `libmpv`. |

## 6. Тесты и CI/CD

- [Переносимые тесты C++](../CMakeLists.txt) проверяют очередь и импорт, HUD, кадры оверлея, JSON, запросы медиа, параметры запуска, перемотку, URL, настройки, качество, воспроизведение и кэш миниатюр.
- В Windows CTest дополнительно запускает `overlay-input`, `backdrop-lifetime`, `recent`, `single-instance` и `ipc-bridge`. Миниатюры на реальных видео проверяет [test-windows.ps1](../scripts/test-windows.ps1).
- [Тест расширения](../tests/extension_background.test.js) запускается через Node.js. [test-installer.ps1](../scripts/test-installer.ps1) вызывает [test-installed-bridge.cjs](../scripts/test-installed-bridge.cjs) при передаче пути к браузеру.
- [Тест геометрии](../tests/window_geometry.cpp) проверяет восстановление окна, [тест журнала](../tests/log_redaction.cpp) проверяет очистку URL, а [тест захвата](../tests/backdrop_lifetime.cpp) измеряет число дескрипторов и GDI-объектов после повторных сеансов.
- **GitHub Actions (`.github/workflows/windows.yml`)** собирает и проверяет проект на `windows-2022` и `windows-2025`. По тегу `vX.Y.Z` публикуются `NoxPlayer_Setup_X.Y.Z.exe`, `NoxPlayer-portable-win-x64.zip`, `NoxPlayer_Bridge_Setup.exe`, `NoxPlayer-Bridge-extension.zip`, `NoxPlayer-Bridge-Chrome-Web-Store.zip` и `SHA256SUMS.txt`.

## Совместимость профиля 1.6.20–1.6.22

[Сериализация настроек](../src/player_settings.cpp) записывает `win_x`, `win_y`, `win_w`, `win_h`, `always_on_top`, `auto_next`, `ram_cache_mb`, `upscaler`, `volume` и `speed`. Ключ always_on_top управляет автоматическим мини-окном. Ручной режим вызывается клавишей I. Старт происходит в обычном окне. Дисковый кэш URL включён постоянно.

Громкость и скорость общие для профиля. При диагностике продолжения просмотра проверяйте и recent.txt, и watch_later. Для конечных положительных значений времени и длительности [completed_position](../src/playback_events.hpp) считает просмотр завершённым за 0,5 секунды до конца. [Контроллер](../src/playback_controller.cpp) удаляет позицию libmpv, а [история](../src/recent.cpp) исключает завершённые записи при загрузке и сохранении.
