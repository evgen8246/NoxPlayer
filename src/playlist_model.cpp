#include "playlist_model.hpp"
#include "http_media_url.hpp"

#include <filesystem>
#include <utility>

namespace fs = std::filesystem;

void PlaylistModel::set_files(std::vector<std::wstring> paths) {
    clear();
    append_files(std::move(paths));
}

void PlaylistModel::append_files(std::vector<std::wstring> paths) {
    for (auto& path : paths) {
        if (path.empty()) continue;
        const auto url = media::parse_http_media_url(path);
        auto title = url ? std::wstring(media::url_display_title(*url)) : fs::path(path).filename().wstring();
        if (title.empty()) title = path;
        items_.push_back({std::move(path), std::move(title), url.has_value()});
    }
}

bool PlaylistModel::remove_at(size_t index) {
    if (index >= items_.size()) return false;
    items_.erase(items_.begin() + static_cast<ptrdiff_t>(index));
    if (items_.empty()) {
        current_index_ = 0;
    } else if (current_index_ >= items_.size()) {
        current_index_ = items_.size() - 1;
    } else if (index < current_index_) {
        --current_index_;
    }
    return true;
}

void PlaylistModel::clear() {
    items_.clear();
    current_index_ = 0;
}

bool PlaylistModel::select(size_t index) {
    if (index >= items_.size()) return false;
    current_index_ = index;
    return true;
}

bool PlaylistModel::next() {
    if (!has_next()) return false;
    ++current_index_;
    return true;
}

bool PlaylistModel::prev() {
    if (!has_prev()) return false;
    --current_index_;
    return true;
}
