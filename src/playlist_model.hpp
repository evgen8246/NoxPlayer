#pragma once

#include <cstddef>
#include <string>
#include <vector>

struct PlaylistItem {
    std::wstring path;
    std::wstring title;
    bool remote = false;
};

struct PlaylistBatch {
    std::vector<PlaylistItem> items;
    bool append = false;
    size_t selected_index = 0;
    bool skip_duplicates = false;
};

enum class PlaylistChange { EmptyInput, Unchanged, Appended, OpenCurrent };

class PlaylistModel {
public:
    PlaylistChange apply(PlaylistBatch batch);
    void clear();

    bool select(size_t index);
    bool next();
    bool prev();

    bool empty() const { return items_.empty(); }
    size_t size() const { return items_.size(); }
    size_t current_index() const { return current_index_; }
    bool has_next() const { return !items_.empty() && (current_index_ + 1) < items_.size(); }
    bool has_prev() const { return !items_.empty() && current_index_ > 0; }

    const PlaylistItem* current() const { return empty() ? nullptr : &items_[current_index_]; }
    const std::vector<PlaylistItem>& items() const { return items_; }

private:
    std::vector<PlaylistItem> items_;
    size_t current_index_ = 0;
};
