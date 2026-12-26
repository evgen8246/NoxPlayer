#include "playlist_model.hpp"

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <set>
#include <utility>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {
using PlaylistKey = std::pair<bool, std::wstring>;

PlaylistKey playlist_key(const PlaylistItem& item) {
    if (item.remote) return {true, item.path};
    return {false, std::filesystem::path(item.path).lexically_normal().make_preferred().wstring()};
}

struct PlaylistKeyLess {
    bool operator()(const PlaylistKey& left, const PlaylistKey& right) const {
#ifdef _WIN32
        if (!left.first && !right.first) {
            return CompareStringOrdinal(left.second.c_str(), -1, right.second.c_str(), -1, TRUE)
                == CSTR_LESS_THAN;
        }
#endif
        return left < right;
    }
};
}

PlaylistChange PlaylistModel::apply(PlaylistBatch batch) {
    if (batch.items.empty()) return PlaylistChange::EmptyInput;
    if (batch.append && batch.skip_duplicates) {
        std::set<PlaylistKey, PlaylistKeyLess> seen;
        for (const auto& item : items_) seen.insert(playlist_key(item));
        std::erase_if(batch.items, [&](const PlaylistItem& item) {
            return !seen.insert(playlist_key(item)).second;
        });
        if (batch.items.empty()) return PlaylistChange::Unchanged;
    }
    if (batch.append && !empty()) {
        items_.insert(items_.end(), std::make_move_iterator(batch.items.begin()),
                      std::make_move_iterator(batch.items.end()));
        return PlaylistChange::Appended;
    }

    items_ = std::move(batch.items);
    current_index_ = batch.selected_index < items_.size() ? batch.selected_index : 0;
    return PlaylistChange::OpenCurrent;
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
