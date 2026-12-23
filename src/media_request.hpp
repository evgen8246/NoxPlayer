#pragma once

#include <optional>
#include <string>
#include <string_view>

struct MediaOpenRequest {
    std::wstring url;
    std::wstring title;
    std::wstring referer;
    std::wstring origin;
    std::wstring user_agent;
    std::wstring cookie;
};

std::optional<MediaOpenRequest> parse_media_request(
    std::string_view json, std::wstring (*decode)(std::string_view));
