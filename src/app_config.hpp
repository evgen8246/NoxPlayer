#pragma once

#include <windows.h>
#include <string>

struct AppConfig {
    int win_x = CW_USEDEFAULT;
    int win_y = CW_USEDEFAULT;
    int win_w = 1280;
    int win_h = 720;
    bool maximized = false;
    bool network_disk_cache = false;
    double volume = 100.0;
    double speed = 1.0;

    static std::wstring config_dir();
    static std::wstring config_file_path();
    static std::wstring watch_later_dir();

    void load();
    void save() const;
};
