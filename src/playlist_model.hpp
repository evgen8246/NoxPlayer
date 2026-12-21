#pragma once

#include <cstddef>
#include <string>
#include <vector>

struct PlaylistItem {
    std::wstring path;
    std::wstring title;
    bool remote = false;
};

class PlaylistModel {
public:
    void set_files(std::vector<std::wstring> paths);
    void append_files(std::vector<std::wstring> paths);
    bool remove_at(size_t index);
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
