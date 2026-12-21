#pragma once

#include <string>

#include "playback_options.hpp"

std::wstring format_speed_chip(double speed);
std::wstring format_speed_menu_label(double speed);
std::wstring format_media_time(double seconds);
std::wstring format_remaining_time(double time_pos, double duration);
std::wstring format_seek_osd(double delta_sec, double time_pos, double duration);
