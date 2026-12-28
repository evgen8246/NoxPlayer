#pragma once
#include <array>
#include <filesystem>
#include <stop_token>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace media {
using Paths = std::vector<std::filesystem::path>;

// Files picked up from a folder and offered by the open dialog. installer.iss
// registers the same list.
inline constexpr std::array<std::u8string_view, 14> video_extensions{
    u8".mp4", u8".mkv", u8".avi", u8".mov", u8".webm", u8".ts", u8".m4v",
    u8".mpg", u8".mpeg", u8".m2ts", u8".wmv", u8".flv", u8".ogv", u8".vob"
};

std::vector<std::wstring> dialog_selection(std::span<const wchar_t> buffer);
Paths expand(const Paths& inputs, std::stop_token stop = {});
}
