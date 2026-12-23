#include "playlist_model.hpp"

#include <iterator>
#include <utility>

PlaylistChange PlaylistModel::apply(PlaylistBatch batch) {
    if (batch.items.empty()) return PlaylistChange::EmptyInput;
    if (batch.append && !empty()) {
        items_.insert(items_.end(), std::make_move_iterator(batch.items.begin()),
                      std::make_move_iterator(batch.items.end()));
        return PlaylistChange::Appended;
    }

    items_ = std::move(batch.items);
    current_index_ = batch.selected_index < items_.size() ? batch.selected_index : 0;
    return PlaylistChange::OpenCurrent;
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
