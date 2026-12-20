#pragma once

#include <array>
#include <string>
#include <string_view>

// Пресеты скорости синхронизированы с меню #spMenu (0.5x .. 2.0x)
inline constexpr std::array<double, 6> kSpeedPresets = {0.5, 0.75, 1.0, 1.25, 1.5, 2.0};

double clamp_playback_speed(double speed);
std::wstring format_speed_chip(double speed);
std::wstring format_speed_menu_label(double speed);
std::wstring format_media_time(double seconds);
std::wstring format_remaining_time(double time_pos, double duration);
std::wstring format_seek_osd(double delta_sec, double time_pos, double duration);

std::string utf16_to_utf8(std::wstring_view wide);
std::wstring utf8_to_utf16(std::string_view utf8);
