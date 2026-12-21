#include "playlist_model.hpp"
#include "http_media_url.hpp"

#include <filesystem>

namespace fs = std::filesystem;

std::wstring PlaylistModel::extract_title(const std::wstring& path) {
    if (path.empty()) return {};
    if (const auto url = media::parse_http_media_url(path)) return std::wstring(media::url_display_title(*url));
    const std::wstring fname = fs::path(path).filename().wstring();
    return fname.empty() ? path : fname;
}

void PlaylistModel::set_files(const std::vector<std::wstring>& paths) {
    items_.clear();
    items_.reserve(paths.size());
    for (const auto& p : paths) {
        if (!p.empty()) {
            items_.push_back({p, extract_title(p)});
        }
    }
    current_index_ = 0;
}

void PlaylistModel::append_files(const std::vector<std::wstring>& paths) {
    const bool was_empty = items_.empty();
    for (const auto& p : paths) {
        if (!p.empty()) {
            items_.push_back({p, extract_title(p)});
        }
    }
    if (was_empty) {
        current_index_ = 0;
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

std::optional<std::wstring> PlaylistModel::current_path() const {
    if (items_.empty() || current_index_ >= items_.size()) return std::nullopt;
    return items_[current_index_].path;
}

std::vector<std::wstring> PlaylistModel::titles() const {
    std::vector<std::wstring> out;
    out.reserve(items_.size());
    for (const auto& item : items_) {
        out.push_back(item.title);
    }
    return out;
}
