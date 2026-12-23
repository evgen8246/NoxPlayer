#ifdef NDEBUG
#undef NDEBUG
#endif

#include "http_media_url.hpp"

#include <cassert>
#include <string>

int main() {
    using namespace media;

    const auto direct = parse_http_media_url(L" \r\nHTTPS://example.test/Film.MP4?token=123#t=15\r\n");
    assert(direct);
    assert(url_display_title(*direct) == L"Film.MP4");

    const auto playlist = parse_http_media_url(L"http://127.0.0.1:8080/a/live.m3u8");
    assert(playlist && playlist->path == L"/a/live.m3u8");

    const auto manifest = parse_http_media_url(L"https://[::1]:443/dash/manifest.mpd");
    assert(manifest && manifest->authority == L"[::1]:443");

    const auto page = parse_http_media_url(L"https://example.test/watch?v=clip.mkv");
    assert(page && page->path == L"/watch");
    const auto trailing = parse_http_media_url(L"https://example.test/video.mkv/");
    assert(trailing);
    assert(url_display_title(*trailing) == L"example.test");

    for (const auto* invalid : {
        L"", L"file:///tmp/clip.mp4", L"http:///clip.mp4",
        L"https://user:password@example.test/movie.mp4",
        L"https://example.test:0/movie.mp4", L"https://example.test:99999/movie.mp4",
        L"http://:8080/movie.mp4", L"http://[::1/movie.mp4",
        L"https://example.test/a.mp4\nhttps://example.test/b.mp4",
        L"https://example.test\\movie.mp4", L"https://example.test/a b.mp4"
    }) {
        assert(!parse_http_media_url(invalid));
    }
    assert(!parse_http_media_url(L"https://example.test/" + std::wstring(max_url_length, L'x')));
    assert(media::has_http_scheme(L"HTTPS://cdn_1.example/a.m3u8"));
    assert(media::has_http_scheme(L"http://x"));
    assert(!media::has_http_scheme(L"file:///c:/a.mp4"));
    assert(!media::has_http_scheme(L"C:\\a.mp4") && !media::has_http_scheme(L"http:"));
}
