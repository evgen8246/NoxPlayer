#pragma once

#include <string>
#include <string_view>

std::string utf16_to_utf8(std::wstring_view wide);
std::wstring utf8_to_utf16(std::string_view utf8);
std::wstring current_exe_path();
