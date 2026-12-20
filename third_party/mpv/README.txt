Положите локально бинарники и заголовки libmpv перед сборкой (build_release.bat):

third_party/mpv/
├── include/
│   └── mpv/
│       └── client.h        (из официального libmpv-dev пакета для Windows x64)
├── lib/
│   └── mpv.lib             (import library для MSVC x64; можно сгенерировать из mpv.def через `lib /def:mpv.def /machine:x64 /out:mpv.lib`)
└── bin/
    ├── libmpv-2.dll        (обязательно — копируется рядом с MiniPlayer.exe)
    └── ffmpeg.exe          (опционально — для генерации превью-миниатюр на таймлайне)
