# Исторический handoff MiniPlayer v3

Этот документ фиксирует исходный проект и ранние решения по интерфейсу. Имена файлов, структура и команды сборки относятся к MiniPlayer v3. Актуальные сведения находятся в [README NoxPlayer](README.md) и [руководстве разработчика](docs/development.md).

## 1. Общее описание и стек

**MiniPlayer** — нативный минималистичный видеоплеер для Windows с кастомным «стеклянным» HUD-интерфейсом.

* **Язык и сборка:** C++20, MSVC (`/W4`), CMake (`CMakeLists.txt`), скрипт сборки `build_release.bat`, установщик Inno Setup (`installer.iss`).
* **Видео и рендер:**
  * `libmpv` (`libmpv-2.dll`, заголовки в `third_party/mpv/include/mpv/client.h` и `third_party/mpv/lib/mpv.lib`) — воспроизведение, треки аудио/субтитров, `video-zoom`, `speed`, `watch_later`.
  * Win32 + Direct3D 11 + Direct2D 1.1 + DirectComposition + DirectWrite — прозрачный HUD-оверлей (`OverlayWindow`).
* **Превью на таймлайне:** фоновый запуск `ffmpeg.exe` (опционально, если лежит рядом с `MiniPlayer.exe`) + декодирование PNG в BGRA32 через WIC (`IWICImagingFactory`).
* **Хранилище данных:** `%APPDATA%\MiniPlayer\` (`player.ini`, `watch_later\`, `mpv.log`, `mpv.log.old`).

---

## 2. История развития проекта и принятые архитектурные решения

### Этап 1. HUD, навигация и зум
* Мгновенное появление HUD при первом `WM_MOUSEMOVE` без задержки (`hud_alpha_ = 1.0f`).
* Автоскрытие HUD и курсора через `2000 мс` после ухода мыши с контролов (удерживается, если открыто меню скорости/аудио-субтитров или идёт скраббинг; при скрытии сбрасывается `last_mouse_pos_`).
* Перемотка `←` / `→` строго на `±5 сек` с целевым временем в OSD (`format_seek_osd`); `Ctrl + ←/→` — переключение глав.
* Масштабирование `video-zoom` в `[-1.0, 2.0]` через `Ctrl + колесо мыши` и пресеты в контекстном меню (`kCmdZoomBase`); обычное колесо регулирует громкость.

### Этап 2. Превью на таймлайне (`ThumbCache` + `ThumbGenerator`)
* LRU-кэш `ThumbCache` на `ThumbFramePtr = std::shared_ptr<const ThumbFrame>` (нулевое копирование `BGRA`-буферов между фоновым воркером, кэшем и UI).
* В `ThumbGenerator` реализована однократная проверка наличия `ffmpeg.exe` при `set_media()` (`FfmpegStatus`), безопасное Win32-экранирование аргументов (`quote_win_arg`), проверка `stop_` до запуска процесса и до отправки кадра, а также полное декодирование PNG в BGRA через `IWICImagingFactory` внутри `ComApartmentGuard` (`COINIT_MULTITHREADED`).
* В `MainWindow`: сообщение `kMsgThumbReady = WM_APP + 4`, сброс `pending_thumb_` под `thumb_mtx_` **строго до** `overlay_.clear_preview_thumbnail()` и `thumb_gen_.set_media(...)`.
* В `OverlayWindow`: единый флаг `needs_redraw` в `WM_MOUSEMOVE`, `set_preview_thumbnail(..., bool redraw = true)` для исключения двойного `render()`, `finish_scrubbing(bool release_capture)` и `invalidate_visual_cache()` при `DEVICE_REMOVED` / `WM_DPICHANGED`.

### Этап 3. Диагностическое логирование `libmpv`
* Подписка `mpv_request_log_messages(mpv_, "warn")` вызывается **после** `mpv_initialize()`.
* Потокобезопасная запись уровней `warn`, `error`, `fatal` в `%APPDATA%\MiniPlayer\mpv.log`, безопасная ротация `> 2 МБ` в `mpv.log.old`, `flush()` на ошибках и закрытие файла в `MpvEngine::shutdown()`.
* В контекстном меню `MainWindow` добавлен пункт `Открыть лог (mpv.log)` (`kCmdOpenMpvLog = 1401`) с запуском через `ShellExecuteW`.

### Этап 4. Стеклянный HUD по HTML-макету (`design/ui_mockup.html`) + финальные правки стиля
* **Критическое требование пользователя по стилю стекла:**
  * **Диагональный блик (`glass_sheen_brush_`) УБРАН.**
  * **Градиентный ободок (`ID2D1LinearGradientBrush`) УБРАН.**
  * В `OverlayWindow` используются **только плоские кэшированные `ID2D1SolidColorBrush`** (равномерная подложка + ровный тонкий ободок `rgba(255, 255, 255, 0.28)`), без пересозданий при ресайзе.
* **Геометрия HUD (в DIP):**
  * Верхняя панель (`28px`): название файла слева (`12px`, `500`), справа капсула оконных кнопок (`top: 3px`, `right: 8px`, `height: 22px`, `radius: 11px`, 3 кнопки `30×22`).
  * Нижняя панель — три раздельные плавающие капсулы (`height: 64px`, `radius: 32px`, `gap: 12px`, `bottom: 28px`, боковой отступ `clamp(12.5%, 24..160)`):
    1. Левая (`64×64`): `Play/Pause` (`52×52`).
    2. Центральная (`flex`, `64px`): слева прошедшее время (`0:42`), справа оставшееся со знаком минуса (`−1:18`), ползунок (трек `5px -> 8px`, палец `17×17 -> 40×26` капсула при зажатии).
    3. Правая (`258×64`): чип скорости (`1,25×` / `1×`, `height: 38px`, `min-width: 70px`), кнопки «Аудио и субтитры», «Громкость», «Во весь экран» (`52×52`).
  * Выпадающие меню (`bottom: 104px`, `radius: 24px`, строки `34px`, `radius: 12px`):
    * `#spMenu` (`184×244`): `0,5×`, `0,75×`, `Обычная` (`1×`), `1,25×`, `1,5×`, `2×`.
    * `#avMenu` (`232×318`): `Аудио` (с пометкой каналов справа), разделитель `1px`, `Субтитры` (`Выкл.`, треки, `Добавить файл…`).
  * Анимация меню и расширения ползунка — через управляемый таймер `kTimerPopupAnim` (`16 мс`), автоматически останавливающийся при завершении перехода.

---

## 3. Структура проекта

```text
MiniPlayer/
├── README.md
├── .gitignore
├── HANDOFF_FULL.md
├── CMakeLists.txt
├── build_release.bat
├── mpv.conf
├── installer.iss
├── design/
│   └── ui_mockup.html
├── resources/
│   ├── app.ico
│   ├── app.manifest
│   ├── MiniPlayer.rc
│   └── resource.h
├── third_party/mpv/          # (положить локально: include/mpv/client.h, lib/mpv.lib, bin/libmpv-2.dll)
└── src/
    ├── main.cpp
    ├── app_config.hpp / .cpp
    ├── win_util.hpp / .cpp
    ├── thumb_cache.hpp / .cpp
    ├── thumb_generator.hpp / .cpp
    ├── mpv_engine.hpp / .cpp
    ├── overlay_window.hpp / .cpp
    └── main_window.hpp / .cpp
```

---

## 4. Сборка и чек-лист ручного QA

1. Поместите `client.h` в `third_party/mpv/include/mpv/`, `mpv.lib` в `third_party/mpv/lib/`, `libmpv-2.dll` (и опционально `ffmpeg.exe`) в `third_party/mpv/bin/`.
2. Запустите `build_release.bat` (MSVC x64, `/W4`).
3. Ручной QA-прогон:
   * HUD: мгновенный показ, скрытие через `2 с` вне контролов, удержание в `#spMenu` и `#avMenu`.
   * Стиль: ровные матовые капсулы с равномерным тонким ободком (без бликов и градиентов).
   * Таймлайн: трек `5px -> 8px`, палец `17×17 -> 40×26`, превью без «призрачного» кадра и без двойного `render()`, разные пропорции (16:9, 4:3, вертикальные), работа без `ffmpeg.exe`.
   * Перемотка `±5 сек` + OSD, `Ctrl + колесо` (зум), `WM_DPICHANGED`, `DEVICE_REMOVED`.
   * `%APPDATA%\MiniPlayer\mpv.log`: запись `warn`/`error`, открытие через ПКМ -> «Открыть лог (mpv.log)», файл не заблокирован после выхода.

### Этап 5. Дополнительные модули интеграции с Windows и плейлист (включены в v2)
* **SMTC (`src/smtc_controller.hpp/.cpp`):** интеграция с системными медиа-кнопками Windows (Play/Pause/Stop/Next/Previous и Seek) через WinRT ABI (`ISystemMediaTransportControlsInterop`, линкуется с `runtimeobject.lib`). Все события безопасно пробрасываются в UI-поток через `kMsgSmtcAction` и `kMsgSmtcSeek`.
* **Прогресс на панели задач (`src/taskbar_progress.hpp/.cpp`):** `ITaskbarList3` (состояния `TBPF_NORMAL`, `TBPF_PAUSED`, `TBPF_NOPROGRESS` + обработка пересоздания проводника `TaskbarButtonCreated`).
* **Боковая панель плейлиста (`src/playlist_model.hpp/.cpp` + `OverlayWindow::draw_playlist_drawer`):** выдвижная стеклянная панель справа в том же плоском стиле (без бликов и градиентов), кнопка «Плейлист» в верхней панели, клавиша `P`, переключение треков `PageUp`/`PageDown`, прокрутка колесом, «+ Добавить» (мультивыбор) и «Очистить».

### Этап 6. Релизная обвязка и ресурсы Windows (включены в v3)
* **`resources/app.manifest`:** ComCtl32 v6 (современные диалоги `GetOpenFileNameW`), Per-Monitor DPI v2 на уровне ОС, `longPathAware`, совместимость с Windows 10/11.
* **`resources/MiniPlayer.rc`, `resources/resource.h`, `resources/app.ico`:** вшитая многоразмерная иконка (16–256 px) в плоском тёмном стиле плеера + `VS_VERSION_INFO` (подключены в `CMakeLists.txt`, `MainWindow` и `installer.iss`).
* **`third_party/mpv/` (`README.txt` + `.gitkeep`):** готовая структура папок `include/mpv/`, `lib/`, `bin/` под SDK `libmpv` и опциональный `ffmpeg.exe`.
* **`.gitignore` и `README.md`:** готово к `git init` и передаче в новую сессию/репозиторий.
