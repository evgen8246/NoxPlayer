## NoxPlayer 1.6.0 для Windows x64

- **Расширение `NoxPlayer Bridge` встроено в установщик:**
  - В `NoxPlayer_Setup_1.6.0.exe` добавлена опция **«Установить расширение для браузера (NoxPlayer Bridge для Chrome/Edge)»** и ярлык в меню «Пуск».
  - Новый установщик `browser_extension/install.bat` (`install.ps1`) сам находит `NoxPlayer.exe`, определяет ID уже установленного расширения в профилях Chrome/Edge/Brave/Yandex (или копирует путь в буфер обмена и открывает `chrome://extensions` / `edge://extensions`), регистрирует Native Messaging и проверяет результат (`runasoriginaluser`, права администратора не требуются).
- **Обновлён `NoxPlayer Bridge` (v1.1.0):**
  - Иконки `16/32/48/128 px` пересобраны из официального логотипа приложения (`resources/logo.png`), логотип добавлен в шапку `popup.html`.
  - Сохранение перехваченных потоков в `chrome.storage.session` (переживает перезапуск service worker в MV3), фильтр типов `webRequest`, защита от двойного клика и обработка ошибок.

### Как обновиться

- **NoxPlayer_Setup_1.6.0.exe** — закройте плеер и запустите установщик поверх предыдущей версии.
- **NoxPlayer-portable-win-x64.zip** — распакуйте архив целиком и запустите `NoxPlayer.exe`.
- **SHA256SUMS.txt** содержит контрольные суммы обоих пакетов.

Установщик и плеер без цифровой подписи Authenticode. Лицензии зависимостей описаны в `THIRD_PARTY.md`.

[Руководство](https://github.com/evgen8246/NoxPlayer/blob/v1.6.0/README.md) · [Изменения с 1.5.9](https://github.com/evgen8246/NoxPlayer/compare/v1.5.9...v1.6.0)
