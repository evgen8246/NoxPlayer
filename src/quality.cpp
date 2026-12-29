#include "quality.hpp"

#include <algorithm>
#include <format>

#include "http_media_url.hpp"

namespace {

constexpr size_t kMaxVariants = 12;

int leading_number(std::wstring_view text) {
    int value = 0;
    for (const wchar_t c : text) {
        if (c < L'0' || c > L'9' || value > 100000) break;
        value = value * 10 + (c - L'0');
    }
    return value;
}

} // namespace

std::vector<StreamVariant> parse_variants(std::wstring_view text) {
    std::vector<StreamVariant> variants;
    while (!text.empty() && variants.size() < kMaxVariants) {
        const size_t end = text.find(L'\n');
        const std::wstring_view line = text.substr(0, end);
        text.remove_prefix(end == text.npos ? text.size() : end + 1);
        const size_t tab = line.find(L'\t');
        if (tab == 0 || tab == line.npos || !media::has_http_scheme(line.substr(tab + 1))) continue;
        variants.push_back({std::wstring(line.substr(0, tab)), std::wstring(line.substr(tab + 1))});
    }
    return variants;
}

std::vector<QualityOption> quality_options(const std::vector<StreamVariant>& variants,
    std::wstring_view current_url, const std::vector<VideoTrack>& tracks) {
    std::vector<QualityOption> options;
    if (variants.size() > 1) {
        for (const auto& variant : variants) {
            options.push_back({variant.label, variant.url, 0, 0, variant.url == current_url});
        }
        std::stable_sort(options.begin(), options.end(), [](const auto& a, const auto& b) {
            return leading_number(a.label) > leading_number(b.label);
        });
        return options;
    }
    if (tracks.size() < 2) return options;

    auto sorted = tracks;
    std::stable_sort(sorted.begin(), sorted.end(), [](const auto& a, const auto& b) {
        return a.height != b.height ? a.height > b.height : a.bitrate > b.bitrate;
    });
    for (const auto& track : sorted) {
        std::wstring label = track.height > 0 ? std::format(L"{}p", track.height)
                                              : track.bitrate > 0 ? std::format(L"{:.1f} Мбит/с", track.bitrate / 1e6)
                                                                  : std::format(L"Вариант {}", track.id);
        const auto same_height = std::count_if(sorted.begin(), sorted.end(),
            [&](const auto& other) { return other.height == track.height; });
        if (same_height > 1 && track.bitrate > 0) {
            label += std::format(L" · {:.1f} Мбит/с", track.bitrate / 1e6);
        }
        options.push_back({label, {}, track.id, track.bitrate, track.selected});
    }
    return options;
}
