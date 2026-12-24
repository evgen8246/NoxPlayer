#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

// Command line inputs handed from a new instance to the running one.
namespace launch {

constexpr size_t kMaxPayloadChars = 512 * 1024;

// Relative paths are resolved against this process's working directory; web
// addresses are kept as they are.
std::wstring absolute_input(const std::wstring& input);

// NUL-terminated strings, back to back. decode() rejects anything malformed.
std::wstring encode(const std::vector<std::wstring>& inputs);
std::optional<std::vector<std::wstring>> decode(std::wstring_view payload);

}
