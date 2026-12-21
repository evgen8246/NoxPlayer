#pragma once

#include <windows.h>
#include <string>

struct AppConfig {
    int win_x = CW_USEDEFAULT;
    int win_y = CW_USEDEFAULT;
    int win_w = 1280;
    int win_h = 720;
    bool maximized = false;
    bool always_on_top = false;
    bool auto_next = true;
    bool network_disk_cache = false;
    int ram_cache_mb = 1024;
    double volume = 100.0;
    double speed = 1.0;

    static int normalize_ram_cache_mb(int mb);

    static std::wstring config_dir();
    static std::wstring config_file_path();
    static std::wstring watch_later_dir();

    void load();
    void save() const;
};
