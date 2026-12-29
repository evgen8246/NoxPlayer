#pragma once

#include <string>
#include <string_view>

// Remove private URL components from diagnostic messages.
std::string redact_log_urls(std::string_view text);
