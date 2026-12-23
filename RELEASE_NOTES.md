## NoxPlayer 1.5.7 для Windows x64

- **Дистрибутив уменьшен почти вдвое (удалён `ffmpeg.exe` — минус 93 МБ):**
  - Генерация миниатюр на таймлайне для локальных файлов переведена с внешнего процесса `ffmpeg.exe` + WIC на ленивый экземпляр `libmpv` через программный рендер (`vo=libmpv`, `MPV_RENDER_API_TYPE_SW`, вывод сразу в `240×dst_h` BGRA).
  - `ffmpeg.exe` больше не копируется в `dist/`, портативный ZIP и установщик (`build_release.bat`, `CMakeLists.txt`, `installer.iss`). Размер папки `dist/` сократился с ~198,6 МБ до **100,6 МБ**.
  - В тестах/CI `scripts/setup-libmpv.ps1` и `scripts/test-windows.ps1` по-прежнему используют `third_party/mpv/bin/ffmpeg.exe` только для генерации тестового видео.
- **Обновлена документация:** описания сборки, состава пакета и архитектуры миниатюр синхронизированы с новым механизмом.

### Как обновиться

- **NoxPlayer_Setup_1.5.7.exe** — закройте плеер и запустите установщик поверх предыдущей версии.
- **NoxPlayer-portable-win-x64.zip** — распакуйте архив целиком и запустите `NoxPlayer.exe`.
- **SHA256SUMS.txt** содержит контрольные суммы обоих пакетов.

Установщик и плеер без цифровой подписи Authenticode. Лицензии зависимостей описаны в `THIRD_PARTY.md`.

[Руководство](https://github.com/evgen8246/NoxPlayer/blob/v1.5.7/README.md) · [Изменения с 1.5.6](https://github.com/evgen8246/NoxPlayer/compare/v1.5.6...v1.5.7)
