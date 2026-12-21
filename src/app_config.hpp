#pragma once

#include <string>

#include "player_settings.hpp"

struct AppConfig : PlayerSettings {
    AppConfig();

    static std::wstring config_dir();
    static std::wstring config_file_path();
    static std::wstring watch_later_dir();

    void load();
    void save() const;
};
