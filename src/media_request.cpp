#include "media_request.hpp"
#include "http_media_url.hpp"
#include "json_text.hpp"

std::optional<MediaOpenRequest> parse_media_request(
    std::string_view json, std::wstring (*decode)(std::string_view)) {
    const auto field = [&](std::string_view key) {
        return decode(json_text::string_field(json, key));
    };

    MediaOpenRequest request;
    request.url = field("url");
    // Browser streams may exceed the direct URL dialog's length limit.
    if (!media::has_http_scheme(request.url)) return std::nullopt;
    request.title = field("title");
    request.referer = field("referer");
    request.origin = field("origin");
    request.user_agent = field("user_agent");
    request.cookie = field("cookie");
    request.variants = parse_variants(field("variants"));
    return request;
}
