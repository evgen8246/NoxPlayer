#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>

// Geometry is in DIPs. Only rows intersecting [top, bottom) can be drawn or selected.
class PlaylistViewport {
public:
    static constexpr float row_height = 34.0f;

    PlaylistViewport() = default;
    PlaylistViewport(float top, float bottom, std::size_t count, float scroll)
        : top_(top), bottom_(std::max(top, bottom)), count_(count) {
        const float height = bottom_ - top_;
        const float max_scroll = std::max(0.0f, count * row_height - height);
        scroll_ = std::clamp(scroll, 0.0f, max_scroll);
        first_ = std::min(count_, static_cast<std::size_t>(scroll_ / row_height));
        end_ = std::min(count_, static_cast<std::size_t>(std::ceil((scroll_ + height) / row_height)));
        if (height == 0) end_ = first_;
    }

    float scroll() const { return scroll_; }
    std::size_t first() const { return first_; }
    std::size_t end() const { return end_; }
    float row_top(std::size_t index) const { return top_ + index * row_height - scroll_; }

    std::optional<std::size_t> hit_test(float y) const {
        if (!(y >= top_ && y < bottom_)) return {};
        const auto row = static_cast<std::size_t>((y - top_ + scroll_) / row_height);
        if (row >= count_) return {};
        return row;
    }

private:
    float top_ = 0, bottom_ = 0, scroll_ = 0;
    std::size_t count_ = 0, first_ = 0, end_ = 0;
};
