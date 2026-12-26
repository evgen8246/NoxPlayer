#include "playlist_model.hpp"

#include <iterator>
#include <utility>
#include <unordered_set>
#include <string_view>

PlaylistChange PlaylistModel::apply(PlaylistBatch batch) {
    if (batch.items.empty()) return PlaylistChange::EmptyInput;
    if (batch.append && !empty()) {
        if (batch.skip_duplicates) {
            // Views refer to items already in the queue, which stays stable
            // until filtering is complete.
            std::unordered_set<std::wstring_view> existing;
            for (const auto& item : items_) existing.insert(item.path);
            std::erase_if(batch.items, [&](const PlaylistItem& item) {
                return existing.contains(item.path);
            });
            if (batch.items.empty()) return PlaylistChange::Unchanged;
        }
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
