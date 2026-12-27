#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "quality.hpp"

struct MediaOpenRequest {
    std::wstring url;
    std::wstring title;
    std::wstring referer;
    std::wstring origin;
    std::wstring user_agent;
    std::wstring cookie;
    std::vector<StreamVariant> variants;
    uint64_t confirmation_id = 0;  // Assigned by IPC, never parsed from JSON.
};

std::optional<MediaOpenRequest> parse_media_request(
    std::string_view json, std::wstring (*decode)(std::string_view));
