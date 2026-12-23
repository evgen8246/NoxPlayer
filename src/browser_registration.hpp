#pragma once

#include <string_view>

// `--register-browser <extension_id>`: writes the Native Messaging manifest next
// to the settings and registers it in HKCU for Chrome and Edge.
bool register_browser_host(std::wstring_view extension_id);
