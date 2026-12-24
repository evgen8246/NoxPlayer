#pragma once

#include <iosfwd>

struct PlayerSettings {
    int win_x = 0;
    int win_y = 0;
    int win_w = 1280;
    int win_h = 720;
    bool maximized = false;
    bool always_on_top = false;
    bool auto_next = true;
    bool network_disk_cache = false;
    int ram_cache_mb = 1024;
    int upscaler = 0;
    double volume = 100.0;
    double speed = 1.0;

    void read(std::istream& input);
    void write(std::ostream& output) const;
};
