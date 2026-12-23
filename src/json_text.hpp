#pragma once

#include <string>
#include <string_view>

// Just enough JSON for the flat Native Messaging objects the bridge exchanges.
namespace json_text {

std::string escape(std::string_view text);

// Value of the first string field named `key`, decoded to UTF-8. Empty when the
// field is missing or is not a string.
std::string string_field(std::string_view json, std::string_view key);

}
