#include "hls_loader.hpp"

#include <algorithm>
#include <charconv>
#include <cwctype>

namespace {
int64_t number(std::string_view value) {
    int64_t result = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
    return parsed.ec == std::errc{} ? result : 0;
}

std::string_view attribute(std::string_view line, std::string_view name) {
    while (!line.empty()) {
        const auto equal = line.find('=');
        if (equal == line.npos) return {};
        const auto key = line.substr(0, equal);
        line.remove_prefix(equal + 1);
        size_t end = 0;
        if (line.starts_with('"')) {
            end = line.find('"', 1);
            if (end == line.npos) return {};
            ++end;
        } else {
            end = line.find(',');
            if (end == line.npos) end = line.size();
        }
        if (key == name) return line.substr(0, end);
        line.remove_prefix(std::min(line.size(), end + 1));
    }
    return {};
}

}

bool is_hls_url(std::wstring_view url) {
    auto path = std::wstring(url.substr(0, url.find_first_of(L"?#")));
    std::transform(path.begin(), path.end(), path.begin(), [](wchar_t c) { return static_cast<wchar_t>(towlower(c)); });
    return path.ends_with(L".m3u8") || path.find(L":hls:manifest") != path.npos;
}

std::vector<VideoTrack> parse_hls_variants(std::string_view manifest) {
    std::vector<VideoTrack> tracks;
    bool variant = false;
    int64_t bandwidth = 0;
    int height = 0;
    while (!manifest.empty()) {
        const auto end = manifest.find('\n');
        auto line = manifest.substr(0, end);
        manifest.remove_prefix(end == manifest.npos ? manifest.size() : end + 1);
        if (line.ends_with('\r')) line.remove_suffix(1);
        constexpr std::string_view prefix = "#EXT-X-STREAM-INF:";
        if (line.starts_with(prefix)) {
            line.remove_prefix(prefix.size());
            bandwidth = number(attribute(line, "BANDWIDTH"));
            const auto resolution = attribute(line, "RESOLUTION");
            const auto x = resolution.find('x');
            const int64_t parsed_height = x == resolution.npos ? 0 : number(resolution.substr(x + 1));
            height = parsed_height > 0 && parsed_height <= 16384 ? static_cast<int>(parsed_height) : 0;
            const auto codecs = attribute(line, "CODECS");
            const bool video_codec = codecs.find("avc1") != codecs.npos || codecs.find("hvc1") != codecs.npos ||
                codecs.find("hev1") != codecs.npos || codecs.find("av01") != codecs.npos ||
                codecs.find("vp09") != codecs.npos || codecs.find("dvhe") != codecs.npos;
            variant = bandwidth > 0 && (height > 0 || video_codec);
        } else if (variant && !line.empty() && line.front() != '#') {
            const bool duplicate = std::any_of(tracks.begin(), tracks.end(),
                [&](const auto& track) { return track.bitrate == bandwidth; });
            if (!duplicate) tracks.push_back({0, height, bandwidth, false});
            variant = false;
        }
    }
    return tracks;
}

