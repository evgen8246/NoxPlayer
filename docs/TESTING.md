# Тесты и проверки NoxPlayer

## Реестр автотестов

Первые 18 тестов регистрирует CTest при включённом BUILD_TESTING. Тест extension-background добавляется при наличии Node.js. Следующие пять тестов запускаются в Windows-сборке. Для thumbnails-test нужны видеофикстуры, которые готовит test-windows.ps1.

| Тест | Исходник | Назначение |
|---|---|---|
| quality | [quality.cpp](../tests/quality.cpp) | Выбор качества |
| log-redaction | [log_redaction.cpp](../tests/log_redaction.cpp) | Очистка URL в журнале |
| playlist | [playlist.cpp](../tests/playlist.cpp) | Очередь и импорт |
| hud-layout | [hud_layout.cpp](../tests/hud_layout.cpp) | Геометрия HUD |
| hud-animation | [hud_animation.cpp](../tests/hud_animation.cpp) | Анимации HUD |
| timeline-layout | [timeline_layout.cpp](../tests/timeline_layout.cpp) | Геометрия шкалы |
| volume-popover | [volume_popover.cpp](../tests/volume_popover.cpp) | Ползунок громкости |
| popup-content | [popup_content.cpp](../tests/popup_content.cpp) | Содержимое меню |
| overlay-frame | [overlay_frame.cpp](../tests/overlay_frame.cpp) | Кадр оверлея |
| json-text | [json_text.cpp](../tests/json_text.cpp) | Обработка JSON |
| media-request | [media_request.cpp](../tests/media_request.cpp) | Разбор запросов Bridge |
| launch-inputs | [launch_inputs.cpp](../tests/launch_inputs.cpp) | Входные аргументы |
| scrub | [scrub_throttle.cpp](../tests/scrub_throttle.cpp) | Ограничение частоты перемотки |
| http-media-url | [http_media_url.cpp](../tests/http_media_url.cpp) | Разбор HTTP URL |
| settings | [settings.cpp](../tests/settings.cpp) | Настройки и запись |
| window-geometry | [window_geometry.cpp](../tests/window_geometry.cpp) | Размеры окна и DPI |
| playback | [playback.cpp](../tests/playback.cpp) | Состояние воспроизведения |
| thumbnail-cache | [thumbnail_cache.cpp](../tests/thumbnail_cache.cpp) | Кэш миниатюр |
| extension-background | [extension_background.test.js](../tests/extension_background.test.js) | Отбор источников, лимит 24, фрагменты MP4, DASH, варианты качества, домен фрейма, навигация и подтверждение запуска |
| overlay-input | [overlay_input.cpp](../tests/overlay_input.cpp) | Ввод и захват указателя |
| backdrop-lifetime | [backdrop_lifetime.cpp](../tests/backdrop_lifetime.cpp) | Ресурсы захвата фона |
| recent | [recent.cpp](../tests/recent.cpp) | История просмотров |
| single-instance | [single_instance.cpp](../tests/single_instance.cpp) | Один экземпляр плеера |
| ipc-bridge | [ipc_bridge.cpp](../tests/ipc_bridge.cpp) | Обмен через IPC |
| thumbnails-test | [thumbnails.cpp](../tests/thumbnails.cpp) | Декодирование миниатюр из видео |

## Проверки пакетов и интеграции

| Точка входа | Что проверяется |
|---|---|
| [test-windows.ps1](../scripts/test-windows.ps1) | Запуск видео и импорт папки, переключение серии, размеры, сворачивание и восстановление, HUD и PiP, настройки, полноэкранный режим, шкала и громкость, сохранение позиции. Параметр ThumbnailTest добавляет тест кадров на видеофикстурах. Параметр UrlTest проверяет URL-диалог, HTTP 404, TLS, дисковый кэш и подтверждение запуска через IPC, смену качества и замену запроса. |
| [test-installed-bridge.cjs](../scripts/test-installed-bridge.cjs) | Расширение в изолированном профиле браузера, Native Messaging, обнаружение потока во вложенном фрейме, HTTP 404 и пауза выбранного видео после подтверждения. |
| [test-installer.ps1](../scripts/test-installer.ps1) | Чистая установка и удаление, файловые ассоциации, отдельный Bridge, Native Messaging, тест установленной копии и обновление с 1.1.0, 1.6.14 или 1.6.19. |
| [windows.yml](../.github/workflows/windows.yml) | CTest и проверки пакетов на Windows Server 2022 и 2025. Сборка установщиков, SHA-256 и публикация после успешных проверок. |
| [measure-startup.ps1](../scripts/measure-startup.ps1) | Сравнение времени старта и проверка закрытия при запуске. Это отдельный ручной запуск измерений. [Методика](development.md). |

## Ручные проверки на физическом ПК

- Проверить медиакнопки, переключение дорожек и внешние субтитры на локальном видео.
- Проверить размеры окна, перемещение между мониторами с разным DPI и возврат из PiP. HUD должен оставаться совмещённым с видео.
- Проверить воспроизведение и восстановление окна на доступных видеокартах.
- После выпуска обновить предыдущую установленную версию из настроек и проверить версию после перезапуска.
- В основном профиле Яндекс Браузера загрузить актуальный Bridge, запустить помощник, проверить автоматическое определение ID и регистрацию. Для старой распакованной копии сверить сообщение с версией и двумя путями. Проверить передачу видео и его паузу во вкладке.

## Запуск и окружение

Для быстрой проверки расширения выполните `node tests/extension_background.test.js`. Для проверки регистрации и передачи видео в Chrome на чистой Windows используйте PowerShell 7 и Node.js. Для генерации видео нужен `third_party/mpv/bin/ffmpeg.exe` из `scripts/setup-libmpv.ps1`. После сборки обоих установщиков из корня проекта выполните

```powershell
$installer = (Resolve-Path ./out_installer/NoxPlayer_Setup_1.6.22.exe).Path
$bridgeInstaller = (Resolve-Path ./out_installer/NoxPlayer_Bridge_Setup.exe).Path
$chrome = "$env:ProgramFiles/Google/Chrome/Application/chrome.exe"
./scripts/test-installer.ps1 -Installer $installer -BridgeInstaller $bridgeInstaller -Browser $chrome
./scripts/test-installer.ps1 -Installer $installer -Browser $chrome -Upgrade -UpgradeFrom 1.6.14
./scripts/test-installer.ps1 -Installer $installer -Browser $chrome -Upgrade -UpgradeFrom 1.6.19
```

Сценарии Яндекс Браузера приведены ниже.

Переносимые тесты (`nox_core`) проверяют разбор JSON, геометрию HUD, меню, ползунок громкости, очередь, отмену импорта, геометрию списка, перемотку, разбор URL, чтение и запись настроек, обработку конца файла, буферизацию и кэш миниатюр. Если установлен Node.js, `ctest` запускает и тест расширения браузера. На Windows добавляются `overlay-input`, `backdrop-lifetime`, `recent`, `single-instance` и `ipc-bridge`, а `thumbnails-test` запускается из `scripts/test-windows.ps1` на реальных видеофикстурах. Для [backdrop-lifetime](../tests/backdrop_lifetime.cpp) код 77 означает пропуск проверки. Такое возможно при сбое инициализации WinRT, D3D11, создания окна или пробного захвата. В этом случае для проверки дескрипторов повторите `ctest --test-dir build-release -C Release -R backdrop-lifetime -V` в интерактивном сеансе Windows. Для переносимой сборки нужен компилятор C++20 с поддержкой `std::format` (например, GCC 14). На Linux выполните

```sh
cmake -S . -B build-tests -DBUILD_PLAYER=OFF -DBUILD_TESTING=ON
cmake --build build-tests
ctest --test-dir build-tests --output-on-failure
```

## Результаты и отложенные проверки

### NoxPlayer 1.6.22 и Bridge 1.3.8

- [Сборка по тегу v1.6.22](https://github.com/evgen8246/NoxPlayer/actions/runs/52768339345) прошла на Windows Server 2022 и 2025. Проверены портативный пакет, установка, удаление, Bridge в Chrome и обновления с 1.1.0, 1.6.14 и 1.6.19. В [выпуске](https://github.com/evgen8246/NoxPlayer/releases/tag/v1.6.22) опубликованы пять пакетов и `SHA256SUMS.txt`. Контрольные суммы совпали.
- В отдельном профиле Chrome на локальном HTTP-сервере NoxPlayer подтвердил запуск DASH и HLS, включая HLS без расширения с проверкой Cookie и Referer. После запросов `init.mp4`, `part1.mp4` и `part2.mp4` оба плейлиста остались в списке. Для проверки новой распакованной копии перезагрузите расширение или используйте чистый профиль.
- На [странице YummyAnime](https://ru.yummyani.me/catalog/item/black-clover-2nd-season) Kodik сообщил о региональном ограничении с кодом `n`. Bridge показал домен `rutube.ru` для соседних роликов. Воспроизведение из Kodik остаётся непроверенным.
- [ ] На странице, где доступно видео Kodik, запустить серию, выбрать карточку с доменом встроенного плеера и сверить серию в NoxPlayer. Проверить паузу выбранного видео после подтверждения запуска.
- [ ] Проверить обновление установленной 1.6.21 до 1.6.22 из настроек плеера. После перезапуска сверить версию плеера и отдельно версию включённой копии Bridge.

### Предыдущие выпуски

[Windows CI](../.github/workflows/windows.yml) собирает Release x64 на Windows Server 2022 и 2025. Тесты охватывают распакованный портативный пакет, установленную копию, двойной клик для входа и выхода из полного экрана, кнопку плейлиста в развёрнутом окне, миниатюры через `libmpv`, перетаскивание ползунка громкости в обычном окне и мини-плеере, перемотку и возобновление просмотра. Диалог URL проверяется на локальном HTTP-видео, HTTP 404 и HTTPS с недоверенным сертификатом. Также проверяются запись и удаление временного кэша, чистая установка, удаление и отдельная установка и удаление Bridge, обновление плеера с 1.1.0 на Server 2022 и с 1.6.14 и 1.6.19 на Server 2025. Скрипт `scripts/test-windows.ps1` запускается через **PowerShell 7 (`pwsh`)**. [Проверки выпуска 1.6.20](https://github.com/evgen8246/NoxPlayer/actions/runs/52590463746)

Проверки выпуска 1.6.21 прошли на Windows Server 2022 и 2025. Обновление 1.6.20 → 1.6.21 подтверждено через настройки установленного плеера на Windows 29 декабря 2026 года. При запуске плеера из тестовой оболочки Windows PowerShell должен видеть системные модули через PSModulePath. При отсутствии Get-FileHash помощник сообщает об ошибке проверки установщика. [Прогон выпуска](https://github.com/evgen8246/NoxPlayer/actions/runs/52603126553).

### Bridge в Яндекс Браузере на чистой Windows

Исходная задача описана в [PR №11](https://github.com/evgen8246/NoxPlayer/pull/11). Нужна чистая Windows VM с уже установленным Яндекс Браузером и Node.js. Доступной VM нет. Попытку добавить установку браузера в GitHub Actions заблокировала среда выполнения до запуска CI.

В версии 1.6.15 в изолированном профиле проверены открытие вкладки расширений и поиск ID. В [Windows CI](../.github/workflows/windows.yml) для проверки установленного моста используется Google Chrome. Остаётся проверить, что Яндекс Браузер на чистой системе использует штатную регистрацию Native Messaging, которую создаёт NoxPlayer.

На существующей Windows под учётной записью пользователя помощник Bridge 1.3.6 автоматически нашёл ID в основном профиле Яндекс Браузера 26.12.1.2556 и зарегистрировал Native Messaging для NoxPlayer 1.6.20. Передача видео проверена в отдельном профиле с той же регистрацией. Проверки на чистой VM остаются открытыми.

- [ ] Чистая установка. Запустить из корня исходников `./scripts/test-installer.ps1 -Installer $installer -BridgeInstaller $bridgeInstaller -Browser $yandex`, где переменные содержат полные пути к установщикам NoxPlayer и Bridge и к `browser.exe`. Проверить, что расширение соединяется с установленным Bridge.
- [ ] Обновление с NoxPlayer 1.6.14. В отдельной чистой VM или после восстановления снимка повторить команду с `-Upgrade -UpgradeFrom 1.6.14`. Проверить, что расширение соединяется с Bridge из обновлённой установки.

### Восстановление положения окна после PiP

- [x] [Прогон bcf4fe6](https://github.com/evgen8246/NoxPlayer/actions/runs/52599944750) от 29 декабря 2026 года подтвердил восстановление окна и HUD после PiP. Сценарий ExercisePipTransitions из [test-windows.ps1](../scripts/test-windows.ps1) прошёл на Windows Server 2025 и 2022 в портативной и установленной копиях, а также после обновления с 1.6.14 и 1.6.19 на Server 2025 и с 1.1.0 на Server 2022.

В [прогоне 294704f](https://github.com/evgen8246/NoxPlayer/actions/runs/52596695182) от 29 декабря 2026 года шаг Restore initial bounds получил для обоих окон прямоугольник (0, 0, 800, 500) вместо (32, 32, 832, 532). Локально воспроизведена гонка в тесте. ExerciseMinimize асинхронно возвращал окно из временной позиции (32, 32) в (0, 0), и ExercisePipTransitions мог принять временные координаты за исходные. Теперь перед проверкой PiP тест ждёт возврата окна на исходную позицию и выравнивания HUD. При повторении сбоя записать DPI, рабочую область монитора и положение до и после восстановления.
