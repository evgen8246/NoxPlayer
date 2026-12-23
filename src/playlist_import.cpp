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

size_t include_siblings(Paths& files, std::stop_token stop) {
    const auto& target = files.front();
    if (!target.has_parent_path()) return 0;

    auto siblings = expand({target.parent_path()}, stop);
    size_t selected = siblings.size();
    for (size_t i = 0; i < siblings.size(); ++i) {
        if (stop.stop_requested()) return 0;
        if (siblings[i] == target) {
            selected = i;
            break;
        }
#ifdef _WIN32
        if (selected == siblings.size() && _wcsicmp(siblings[i].c_str(), target.c_str()) == 0) {
            std::error_code error;
            if (std::filesystem::equivalent(siblings[i], target, error)) selected = i;
        }
#endif
    }
    if (selected < siblings.size()) {
        files = std::move(siblings);
        return selected;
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
