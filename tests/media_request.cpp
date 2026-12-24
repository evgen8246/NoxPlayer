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
    const auto many = parse_media_request(
        R"({"url":"https://e.org/720","variants":"720p\thttps://e.org/720\n360p\thttps://e.org/360"})", ascii);
    assert(many && many->variants.size() == 2 && many->variants[1].label == L"360p");
    assert(many->variants[1].url == L"https://e.org/360");
}
