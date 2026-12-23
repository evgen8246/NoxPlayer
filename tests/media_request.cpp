#ifdef NDEBUG
#undef NDEBUG
#endif
#include "media_request.hpp"
#include <cassert>

static std::wstring ascii(std::string_view value) {
    return {value.begin(), value.end()};
}

int main() {
    assert(!parse_media_request("{}", ascii));
    assert(!parse_media_request(R"({"url":"file:///movie.mp4"})", ascii));
    const auto request = parse_media_request(
        R"({"url":"https://example.org/live","title":"Live","user_agent":"UA","referer":"R","origin":"O","cookie":"C"})",
        ascii);
    assert(request && request->url == L"https://example.org/live");
    assert(request->title == L"Live" && request->user_agent == L"UA");
    assert(request->referer == L"R" && request->origin == L"O" && request->cookie == L"C");
    const auto long_url = "http://example.org/" + std::string(9000, 'a');
    const auto stream = parse_media_request(R"({"url":")" + long_url + R"("})", ascii);
    assert(stream && stream->url == ascii(long_url) && stream->cookie.empty());
}
