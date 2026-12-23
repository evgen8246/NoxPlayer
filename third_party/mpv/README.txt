Зависимости NoxPlayer для Windows x64

Для воспроизведения сборки CI запустите из x64 Native Tools Command Prompt
в корне проекта:

    powershell -NoProfile -File scripts/setup-libmpv.ps1
    powershell -NoProfile -File scripts/setup-vulkan-loader.ps1
    build_release.bat

Первый скрипт требует 7-Zip в PATH. Он скачивает закреплённые LGPL-пакеты,
проверяет SHA-256 и создаёт mpv.lib средствами MSVC. Второй собирает
совместимый Vulkan Loader. Сторонние бинарные файлы игнорируются Git.

third_party/mpv/
  include/mpv/client.h
  include/mpv/render.h
  lib/mpv.lib
  bin/libmpv-2.dll
  bin/vulkan-1.dll
  bin/VULKAN-LOADER-LICENSE.txt
  bin/ffmpeg.exe

Для сборки необходимы client.h, render.h, mpv.lib и libmpv-2.dll. Для поставляемой
сборки libmpv также нужен Vulkan Loader. ffmpeg.exe скачивается скриптом
только для генерации тестовых видео в CI и не входит в публикуемые пакеты
(миниатюры локальных видео рендерятся напрямую через libmpv). При ручной
сборке с другим SDK проверьте совместимость файлов и лицензии.

Сведения об источниках и лицензиях приведены в ../THIRD_PARTY.md.
