#include "player_settings.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <istream>
#include <ostream>
#include <string>
#include <string_view>

#include "playback_options.hpp"

namespace {
std::string_view trim(std::string_view text) {
    constexpr std::string_view space = " \t\r";
    const auto first = text.find_first_not_of(space);
    if (first == text.npos) return {};
    return text.substr(first, text.find_last_not_of(space) - first + 1);
}

void read_flag(std::string_view text, bool& value) {
    if (text == "1" || text == "true") value = true;
    if (text == "0" || text == "false") value = false;
}

template<class T>
bool read_number(std::string_view text, T& value) {
    if (text.empty()) return false;
    const auto end = text.data() + text.size();
    const auto [ptr, error] = std::from_chars(text.data(), end, value);
    return error == std::errc{} && ptr == end && std::isfinite(value);
}
}

void PlayerSettings::read(std::istream& input) {
    std::string line;
    while (std::getline(input, line)) {
        const auto eq = line.find('=');
        if (eq == line.npos) continue;
        const auto key = trim(std::string_view(line).substr(0, eq));
        const auto val = trim(std::string_view(line).substr(eq + 1));
        int number{};
        double scalar{};
        if (key == "maximized") read_flag(val, maximized);
        else if (key == "always_on_top") read_flag(val, always_on_top);
        else if (key == "auto_next") read_flag(val, auto_next);
        else if (key == "network_disk_cache") read_flag(val, network_disk_cache);
        else if (key == "volume" && read_number(val, scalar)) volume = clamp_volume(scalar);
        else if (key == "speed" && read_number(val, scalar)) speed = clamp_playback_speed(scalar);
        else if (read_number(val, number)) {
            if (key == "win_x") win_x = number;
            else if (key == "win_y") win_y = number;
            else if (key == "win_w") win_w = std::clamp(number, 480, 7680);
            else if (key == "win_h") win_h = std::clamp(number, 320, 4320);
            else if (key == "ram_cache_mb") ram_cache_mb = ram_cache_preset(number).total_mb;
            else if (key == "upscaler") upscaler = clamp_upscaler_preset(number);
        }
    }
}

void PlayerSettings::write(std::ostream& out) const {
    out << std::format("win_x={}\n", win_x);
    out << std::format("win_y={}\n", win_y);
    out << std::format("win_w={}\n", win_w);
    out << std::format("win_h={}\n", win_h);
    out << std::format("maximized={}\n", maximized ? 1 : 0);
    out << std::format("always_on_top={}\n", always_on_top ? 1 : 0);
    out << std::format("auto_next={}\n", auto_next ? 1 : 0);
    out << std::format("network_disk_cache={}\n", network_disk_cache ? 1 : 0);
    out << std::format("ram_cache_mb={}\n", ram_cache_preset(ram_cache_mb).total_mb);
    out << std::format("upscaler={}\n", clamp_upscaler_preset(upscaler));
    out << std::format("volume={:.1f}\n", clamp_volume(volume));
    out << std::format("speed={:.2f}\n", clamp_playback_speed(speed));
}
