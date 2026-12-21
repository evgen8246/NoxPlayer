#pragma once

#include <cstddef>
#include <optional>
#include <string_view>

namespace media {

inline constexpr std::size_t max_url_length = 8192;

struct HttpMediaUrl {
    std::wstring_view url;
    std::wstring_view authority;
    std::wstring_view path;
};

std::optional<HttpMediaUrl> parse_http_media_url(std::wstring_view text);
std::wstring_view url_display_title(const HttpMediaUrl& url);

}
