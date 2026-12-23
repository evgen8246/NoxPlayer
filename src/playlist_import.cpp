#include "playlist_import.hpp"
#include "http_media_url.hpp"

#include <cwchar>
#include <utility>

namespace media {

Paths resolve_inputs(const std::vector<std::wstring>& paths) {
    media::Paths inputs;
    inputs.reserve(paths.size());
    for (const auto& path : paths) {
        auto& input = inputs.emplace_back(path);
        if (input.empty() || input.is_absolute() || media::parse_http_media_url(path)) continue;
        std::error_code error;
        auto absolute = std::filesystem::absolute(input, error);
        if (!error) input = std::move(absolute);
    }
    return inputs;
}

namespace {
PlaylistItem stream_item(std::wstring&& path, HttpMediaUrl url) {
    auto title = std::wstring(url_display_title(url));
    if (title.empty()) title = path;
    return {std::move(path), std::move(title), true};
}

bool same_path(const std::filesystem::path& a, const std::filesystem::path& b) {
#ifdef _WIN32
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
#else
    return a == b;
#endif
}

size_t include_siblings(Paths& files, std::stop_token stop) {
    const auto& target = files.front();
    if (!target.has_parent_path() || parse_http_media_url(target.wstring())) return 0;

    auto siblings = expand({target.parent_path()}, stop);
    for (size_t i = 0; i < siblings.size(); ++i) {
        if (stop.stop_requested()) return 0;
        if (same_path(siblings[i], target)) {
            files = std::move(siblings);
            return i;
        }
    }
    // Explicit inputs can be playable even when excluded by the directory filter.
    return 0;
}
}

PlaylistBatch prepare_import(const Paths& inputs, bool append, std::stop_token stop) {
    if (stop.stop_requested()) return {};
    if (inputs.size() == 1) {
        auto path = inputs.front().wstring();
        if (const auto url = parse_http_media_url(path)) {
            return {{stream_item(std::move(path), *url)}, append, 0};
        }
    }
    auto files = expand(inputs, stop);
    PlaylistBatch batch;
    batch.append = append;
    if (!append && files.size() == 1 && inputs.size() == 1 && files.front() == inputs.front()) {
        batch.selected_index = include_siblings(files, stop);
    }

    batch.items.reserve(files.size());
    for (const auto& file : files) {
        if (stop.stop_requested()) return {};
        auto path = file.wstring();
        if (const auto url = parse_http_media_url(path)) {
            batch.items.push_back(stream_item(std::move(path), *url));
        } else {
            auto title = file.filename().wstring();
            if (title.empty()) title = path;
            batch.items.push_back({std::move(path), std::move(title), false});
        }
    }
    return batch;
}

}
