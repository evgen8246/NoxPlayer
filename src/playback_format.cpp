#include "playback_format.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>

std::wstring format_speed_chip(double speed) {
    const double s = clamp_playback_speed(speed);
    if (std::abs(s - 0.5) < 0.01)  return L"0,5×";
    if (std::abs(s - 0.75) < 0.01) return L"0,75×";
    if (std::abs(s - 1.0) < 0.01)  return L"1×";
    if (std::abs(s - 1.25) < 0.01) return L"1,25×";
    if (std::abs(s - 1.5) < 0.01)  return L"1,5×";
    if (std::abs(s - 1.75) < 0.01) return L"1,75×";
    return L"2×";
}

std::wstring format_speed_menu_label(double speed) {
    const double s = clamp_playback_speed(speed);
    if (std::abs(s - 1.0) < 0.01) return L"Обычная";
    return format_speed_chip(s);
}

std::wstring format_media_time(double seconds) {
    if (!std::isfinite(seconds) || seconds < 0.0) seconds = 0.0;
    const int total = static_cast<int>(std::min(seconds, static_cast<double>(std::numeric_limits<int>::max())));
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    if (h > 0) return std::format(L"{}:{:02}:{:02}", h, m, s);
    return std::format(L"{}:{:02}", m, s);
}

std::wstring format_remaining_time(double time_pos, double duration) {
    const double d = (std::isfinite(duration) && duration > 0.0) ? duration : 0.0;
    const double p = (std::isfinite(time_pos) && time_pos > 0.0) ? time_pos : 0.0;
    return L"−" + format_media_time(std::max(0.0, d - p));
}

std::wstring format_seek_osd(double delta_sec, double time_pos, double duration) {
    double target = (std::isfinite(time_pos) ? time_pos : 0.0) + delta_sec;
    if (target < 0.0) target = 0.0;
    if (duration > 0.0 && target > duration) target = duration;

    const wchar_t sign = (delta_sec < 0.0) ? L'−' : L'+';
    const int step = static_cast<int>(std::llround(std::abs(delta_sec)));
    return std::format(L"{}{} сек · {}", sign, step, format_media_time(target));
}
