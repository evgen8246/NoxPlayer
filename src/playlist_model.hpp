#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

struct PlaylistItem {
    std::wstring path;
    std::wstring title;
};

class PlaylistModel {
public:
    void set_files(const std::vector<std::wstring>& paths);
    void append_files(const std::vector<std::wstring>& paths);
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

    std::optional<std::wstring> current_path() const;
    const std::vector<PlaylistItem>& items() const { return items_; }
    std::vector<std::wstring> titles() const;

private:
    static std::wstring extract_title(const std::wstring& path);

    std::vector<PlaylistItem> items_;
    size_t current_index_ = 0;
};
