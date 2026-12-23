## NoxPlayer 1.6.2 для Windows x64

- **Глубокий рефакторинг `MainWindow` и оверлея:**
  - Логика геометрии окна, расчёта перекрытия Z-order (`DWMWA_EXTENDED_FRAME_BOUNDS` + `CombineRgn`), полноэкранного режима и мини-окна вынесена из `main_window.cpp` (−274 строки) в отдельный модуль `src/main_window_layout.cpp`.
  - Унифицирован конечный автомат мини-окна через единые методы `enter_auto_pip()` и `exit_pip()` (убрано дублирование в 5 точках входа).
  - Вынесен общий хелпер `current_exe_path()` в `win_util.hpp/.cpp` (переиспользуется в `ipc_bridge.cpp` и `mpv_startup.cpp`).
  - Добавлен общий метод `OverlayWindow::hud_glass()` (убраны 5 дублирующих расчётов непрозрачности мини-панели) и удалены неиспользуемые константы `kMenuBottomOffset`, `kAvMenuHeight`.

### Как обновиться

- **NoxPlayer_Setup_1.6.2.exe** — закройте плеер и запустите установщик поверх предыдущей версии.
- **NoxPlayer-portable-win-x64.zip** — распакуйте архив целиком и запустите `NoxPlayer.exe`.
- **SHA256SUMS.txt** содержит контрольные суммы обоих пакетов.

Установщик и плеер без цифровой подписи Authenticode. Лицензии зависимостей описаны в `THIRD_PARTY.md`.

[Руководство](https://github.com/evgen8246/NoxPlayer/blob/v1.6.2/README.md) · [Изменения с 1.6.1](https://github.com/evgen8246/NoxPlayer/compare/v1.6.1...v1.6.2)
