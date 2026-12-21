# Разработка NoxPlayer

> Подробное описание архитектуры, история всех стадий разработки (до `1.3.0`) и список задач для продолжения работы находятся в [PROJECT_HANDOFF.md](PROJECT_HANDOFF.md).

## Сборка Windows x64

Нужны Visual Studio 2022 с рабочей нагрузкой C++ для классических приложений, Windows SDK, CMake 3.24 или новее и 7-Zip в `PATH`. Для установщика нужен Inno Setup 6. Откройте **x64 Native Tools Command Prompt** и из корня репозитория выполните:

```cmd
powershell -NoProfile -File scripts/setup-libmpv.ps1
powershell -NoProfile -File scripts/setup-vulkan-loader.ps1
build_release.bat
ctest --test-dir build-release -C Release --output-on-failure
```

Скрипты проверяют SHA‑256 закреплённых пакетов. Первый устанавливает libmpv и FFmpeg и создаёт импортную библиотеку MSVC. Второй собирает Vulkan Loader из исходников. Раскладка SDK описана в [инструкции](../third_party/mpv/README.txt).

`build_release.bat` пересоздаёт каталог `dist/`. Для установки скомпилируйте [installer.iss](../installer.iss) в Inno Setup. Установщик выводится в `out_installer/`. Для портативного запуска сохраняйте все файлы `dist/` вместе.

## Устройство проекта

| Участок | Ответственность |
|---|---|
| [main.cpp](../src/main.cpp), [main_window.cpp](../src/main_window.cpp) | Запуск приложения, флаги `--native-host` / `--register-browser`, сообщения Win32 и координация модулей |
| [main_window_playback.cpp](../src/main_window_playback.cpp) | Загрузка медиа, автопереход, связь с HUD, SMTC и панелью задач |
| [main_window_commands.cpp](../src/main_window_commands.cpp), [main_window_url.cpp](../src/main_window_url.cpp), [main_window_settings.cpp](../src/main_window_settings.cpp) | Контекстное меню, диалоги файлов, URL и настроек |
| [ipc_bridge.hpp](../src/ipc_bridge.hpp), [ipc_bridge.cpp](../src/ipc_bridge.cpp) | Native Messaging хост (`--native-host`), регистрация в реестре HKCU для Chrome/Edge и Named Pipe сервер |
| [browser_extension/](../browser_extension/) | Расширение Manifest V3 для перехвата HLS/DASH-потоков (включая `iframe` Kodik) |
| [mpv_engine.cpp](../src/mpv_engine.cpp), [playback_state.hpp](../src/playback_state.hpp) | Сеанс libmpv, открытие медиа и обработка событий |
| [mpv_commands.cpp](../src/mpv_commands.cpp), [mpv_metadata.cpp](../src/mpv_metadata.cpp), [mpv_log.cpp](../src/mpv_log.cpp) | Управление воспроизведением, чтение свойств и освобождение узлов libmpv, журнал |
| [playback_events.hpp](../src/playback_events.hpp), [playback_options.hpp](../src/playback_options.hpp), [playback_format.cpp](../src/playback_format.cpp) | Автопереход, буферизация, общие лимиты и форматирование |
| [overlay_menus.cpp](../src/overlay_menus.cpp), [playlist_viewport.hpp](../src/playlist_viewport.hpp) | Меню, отрисовка видимых строк плейлиста и выбор строки мышью |
| [overlay_window.cpp](../src/overlay_window.cpp), [overlay_input.cpp](../src/overlay_input.cpp), [overlay_draw.cpp](../src/overlay_draw.cpp), [overlay_graphics.cpp](../src/overlay_graphics.cpp) | Жизненный цикл HUD, ввод (включая ресайз за края), компактная верхняя панель, тултипы и ресурсы DirectX |
| [media_import.cpp](../src/media_import.cpp), [media_inputs.cpp](../src/media_inputs.cpp), [playlist_model.cpp](../src/playlist_model.cpp) | Фоновый обход папок, фильтрация, сортировка и очередь |
| [thumb_generator.cpp](../src/thumb_generator.cpp), [thumb_decoder.cpp](../src/thumb_decoder.cpp), [thumb_cache.cpp](../src/thumb_cache.cpp) | Рабочий поток миниатюр, FFmpeg/WIC и LRU |
| [player_settings.cpp](../src/player_settings.cpp), [app_config.cpp](../src/app_config.cpp), [smtc_controller.cpp](../src/smtc_controller.cpp), [taskbar_progress.cpp](../src/taskbar_progress.cpp) | Настройки, системные медиакнопки и прогресс на панели задач |

[HTML-макет](../design/ui_mockup.html) показывает ранний вариант HUD. Текущий интерфейс определяется ресурсами и кодом Win32. Пакеты содержат [mpv.conf](../mpv.conf), а режим буферизации и проверку TLS при открытии URL задаёт `MpvEngine` через параметры конкретного сетевого файла.

## Границы модулей

CMake собирает переносимое ядро `nox_core` для приложения и тестов. Разбор `player.ini` работает с потоками C++. За каталог и атомарную замену файла в Windows отвечает `AppConfig`. Неизвестные ключи и некорректные значения пропускаются. Точные лимиты кэша и время опережающего чтения задаёт таблица `kRamCachePresets`.

`MainWindow` владеет движком и очередью. Оба объекта живут дольше оверлея. Он читает их по константным ссылкам в потоке UI. Рабочие потоки импорта и миниатюр передают результаты через очереди и уведомления. Изменять модели из рабочих потоков нельзя.

При прокрутке `PlaylistViewport` вычисляет диапазон видимых строк и индекс строки под курсором в DIP. Заголовок и нижние кнопки исключены из области выбора. При смене медиа сбрасываются перетаскивание и превью. Для URL генератор миниатюр пропускает даже поиск FFmpeg.

## Проверки

Шесть переносимых тестов проверяют очередь, отмену импорта, геометрию списка, перемотку, разбор URL, чтение и запись настроек, обработку конца файла, буферизацию и кэш миниатюр. Для сборки нужен компилятор C++20 с поддержкой `std::format` (например, GCC 14). На Linux выполните

```sh
cmake -S . -B build-tests -DBUILD_PLAYER=OFF -DBUILD_TESTING=ON
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

[Windows CI](../.github/workflows/windows.yml) собирает Release x64 на Windows Server 2022 и 2025. Тесты охватывают распакованный портативный пакет, установленную копию, плейлист, кадры из FFmpeg/WIC, перемотку и возобновление просмотра. Диалог URL проверяется на локальном HTTP-видео, HTTP 404 и HTTPS с недоверенным сертификатом. Также проверяются запись и удаление временного кэша, чистая установка, удаление и обновление с 1.1.0 на Server 2022. Скрипт `scripts/test-windows.ps1` запускается через **PowerShell 7 (`pwsh`)**. [Журнал релизной сборки 1.3.0](https://github.com/evgen8246/NoxPlayer/actions/runs/50847884302)

Для ручного QA на физических ПК остаются аппаратные медиакнопки, видеокарты, мониторы с разным DPI, дорожки и внешние субтитры. Сканирование папок отменяется между файловыми операциями. Если сетевой вызов завис в ОС, закрытие может ждать его возврата.

## Выпуск

Обновите версию проекта в CMake, версию ресурсов EXE, манифеста и установщика, а также заметки к выпуску. После проверок тег `vX.Y.Z` запускает сборку и публикацию. GitHub Actions публикует установщик и портативный ZIP только после прохождения обеих Windows-сборок и сверки SHA‑256. Пакеты для публикации берутся из сборки Windows Server 2022.
