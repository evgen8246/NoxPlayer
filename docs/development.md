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
| [main_window_commands.cpp](../src/main_window_commands.cpp), [main_window_url.cpp](../src/main_window_url.cpp), [main_window_settings.cpp](../src/main_window_settings.cpp) | Контекстное меню, диалоги файлов, URL и настроек |
| [ipc_bridge.hpp](../src/ipc_bridge.hpp), [ipc_bridge.cpp](../src/ipc_bridge.cpp) | Native Messaging хост (`--native-host`), регистрация в реестре HKCU для Chrome/Edge и Named Pipe сервер |
| [browser_extension/](../browser_extension/) | Расширение Manifest V3 для перехвата HLS/DASH-потоков (включая `iframe` Kodik) |
| [mpv_engine.cpp](../src/mpv_engine.cpp), [playback_state.hpp](../src/playback_state.hpp) | Команды libmpv (`load_file`, `load_stream`), лимиты буфера ОЗУ, `eof-reached`, события, состояние и журнал |
| [overlay_window.cpp](../src/overlay_window.cpp), [overlay_input.cpp](../src/overlay_input.cpp), [overlay_draw.cpp](../src/overlay_draw.cpp), [overlay_graphics.cpp](../src/overlay_graphics.cpp) | Жизненный цикл HUD, ввод (включая ресайз за края), компактная верхняя панель, тултипы и ресурсы DirectX |
| [media_import.cpp](../src/media_import.cpp), [media_inputs.cpp](../src/media_inputs.cpp), [playlist_model.cpp](../src/playlist_model.cpp) | Фоновый обход папок, фильтрация, сортировка и очередь |
| [thumb_generator.cpp](../src/thumb_generator.cpp), [thumb_decoder.cpp](../src/thumb_decoder.cpp), [thumb_cache.cpp](../src/thumb_cache.cpp) | Рабочий поток миниатюр, FFmpeg/WIC и LRU |
| [app_config.cpp](../src/app_config.cpp), [smtc_controller.cpp](../src/smtc_controller.cpp), [taskbar_progress.cpp](../src/taskbar_progress.cpp) | Настройки, системные медиакнопки и прогресс на панели задач |

[HTML-макет](../design/ui_mockup.html) показывает ранний вариант HUD. Текущий интерфейс определяется ресурсами и кодом Win32. Пакеты содержат [mpv.conf](../mpv.conf), а режим буферизации и проверку TLS при открытии URL задаёт `MpvEngine` через параметры конкретного сетевого файла.

## Проверки

На Linux можно запустить переносимые тесты очереди, отмены импорта, перемотки и разбора URL:

```sh
cmake -S . -B build-tests -DBUILD_PLAYER=OFF -DBUILD_TESTING=ON
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

[Windows CI](../.github/workflows/windows.yml) собирает Release x64 на Windows Server 2022 и 2025. Тесты охватывают распакованный портативный пакет, установленную копию, плейлист, кадры из FFmpeg/WIC, перемотку и возобновление просмотра. Диалог URL проверяется на локальном HTTP-видео, HTTP 404 и HTTPS с недоверенным сертификатом. Также проверяются запись и удаление временного кэша, чистая установка, удаление и обновление с 1.1.0 на Server 2022. Скрипт `scripts/test-windows.ps1` запускается через **PowerShell 7 (`pwsh`)**. [Журнал релизной сборки 1.3.0](https://github.com/evgen8246/NoxPlayer/actions/runs/50847884302)

Для ручного QA на физических ПК остаются аппаратные медиакнопки, видеокарты, мониторы с разным DPI, дорожки и внешние субтитры. Сканирование папок отменяется между файловыми операциями. Если сетевой вызов завис в ОС, закрытие может ждать его возврата.

## Выпуск

Обновите версию проекта в CMake, версию ресурсов EXE, манифеста и установщика, а также заметки к выпуску. После проверок тег `vX.Y.Z` запускает сборку и публикацию. GitHub Actions публикует установщик и портативный ZIP только после прохождения обеих Windows-сборок и сверки SHA‑256. Пакеты для публикации берутся из сборки Windows Server 2022.
