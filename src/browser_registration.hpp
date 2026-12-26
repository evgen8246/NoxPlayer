#pragma once

#include <string_view>

bool is_browser_extension_id(std::wstring_view id);

// `--register-browser <extension_id>`: writes the Native Messaging manifest next
// to the settings and registers it in HKCU for Chrome and Edge.
bool register_browser_host(std::wstring_view extension_id, bool chrome_only = false);
