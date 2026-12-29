#ifdef NDEBUG
#undef NDEBUG
#endif

#include "quality.hpp"
#include "hls_loader.hpp"

#include <cassert>

int main() {
    const auto hls = parse_hls_variants(
        "#EXTM3U\n#EXT-X-STREAM-INF:BANDWIDTH=900000,RESOLUTION=640x360,CODECS=\"avc1,mp4a\"\nlow.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=3000000,RESOLUTION=1280x720\nhigh.m3u8\n"
        "#EXT-X-STREAM-INF:BANDWIDTH=128000\naudio.m3u8\n");
    assert(hls.size() == 2 && hls[0].height == 360 && hls[1].bitrate == 3000000);
    const auto no_resolution = parse_hls_variants(
        "#EXT-X-STREAM-INF:BANDWIDTH=1200000,CODECS=\"avc1.64001f,mp4a.40.2\"\nvideo.m3u8\n");
    assert(no_resolution.size() == 1 && no_resolution[0].bitrate == 1200000);
    assert(is_hls_url(L"https://cdn/video.M3U8?token=abc"));
    assert(!is_hls_url(L"https://cdn/video.mp4?file=x.m3u8"));
    const auto variants = parse_variants(
        L"360p\thttps://c/360.m3u8\n720p\thttps://c/720.m3u8\nbad\tfile:///x\nnotab\n\thttps://c/n");
    assert(variants.size() == 2);
    auto options = quality_options(variants, L"https://c/360.m3u8", {});
    assert(options.size() == 2 && options[0].label == L"720p" && !options[0].selected);
    assert(options[1].selected && options[1].url == L"https://c/360.m3u8");

    options = quality_options({}, L"u", {{1, 480, 1000000, false}, {2, 1080, 5000000, true}});
    assert(options.size() == 2 && options[0].label == L"1080p" && options[0].video_id == 2);
    assert(options[0].selected && options[0].bitrate == 5000000 && options[0].url.empty());

    options = quality_options({}, L"u", {{1, 720, 1500000, true}, {2, 720, 3000000, false}});
    assert(options[0].video_id == 2 && options[0].label != options[1].label);
    assert(quality_options({}, L"u", {{1, 720, 0, true}}).empty());
    assert(quality_options({variants[0]}, L"u", {}).empty());
}
