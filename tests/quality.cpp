#ifdef NDEBUG
#undef NDEBUG
#endif

#include "quality.hpp"

#include <cassert>

int main() {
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
