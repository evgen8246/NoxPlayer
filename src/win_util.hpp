#pragma once

#include <filesystem>
#include <string>
#include <string_view>

std::string utf16_to_utf8(std::wstring_view wide);
std::wstring utf8_to_utf16(std::string_view utf8);
std::wstring current_exe_path();

// Writes a temporary sibling first and then replaces the target, so a failed
// write never truncates the previous file. Line endings follow text mode.
bool write_file_atomically(const std::filesystem::path& path, std::string_view text);
