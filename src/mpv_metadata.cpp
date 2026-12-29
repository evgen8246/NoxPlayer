#include "mpv_engine.hpp"

#include <mpv/client.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <span>
#include <utility>

#include "win_util.hpp"

namespace {

// Own only nodes returned by mpv_get_property. The children are borrowed.
class NodeProperty {
public:
    NodeProperty(mpv_handle* mpv, const char* name) {
        valid_ = mpv && mpv_get_property(mpv, name, MPV_FORMAT_NODE, &node_) >= 0;
    }
    ~NodeProperty() {
        if (valid_) mpv_free_node_contents(&node_);
    }
    NodeProperty(const NodeProperty&) = delete;
    NodeProperty& operator=(const NodeProperty&) = delete;

    const mpv_node* get() const { return valid_ ? &node_ : nullptr; }

    std::span<const mpv_node> elements() const {
        if (!valid_ || node_.format != MPV_FORMAT_NODE_ARRAY || !node_.u.list) return {};
        const auto& list = *node_.u.list;
        return {list.values, static_cast<size_t>(list.num)};
    }

private:
    mpv_node node_{};
    bool valid_ = false;
};

const mpv_node* field(const mpv_node& node, std::string_view key, mpv_format format) {
    if (node.format != MPV_FORMAT_NODE_MAP || !node.u.list) return nullptr;
    const auto& fields = *node.u.list;
    for (int i = 0; i < fields.num; ++i) {
        if (fields.keys[i] && key == fields.keys[i] && fields.values[i].format == format) {
            return &fields.values[i];
        }
    }
    return nullptr;
}

std::wstring text_field(const mpv_node& node, std::string_view key) {
    const auto* value = field(node, key, MPV_FORMAT_STRING);
    return value && value->u.string ? utf8_to_utf16(value->u.string) : std::wstring{};
}

std::wstring channel_label(int64_t count) {
    switch (count) {
        case 1: return L"Моно";
        case 2: return L"Стерео";
        case 6: return L"5.1";
        case 8: return L"7.1";
        default: return {};
    }
}

}

void MpvEngine::refresh_tracks() {
    state_.audio_tracks.clear();
    state_.sub_tracks.clear();
    const NodeProperty tracks(mpv_, "track-list");
    std::vector<VideoTrack> video;
    for (const auto& item : tracks.elements()) {
        TrackInfo track;
        track.type = text_field(item, "type");
        if (track.type == L"video") {
            const auto* art = field(item, "albumart", MPV_FORMAT_FLAG);
            const auto number = [&](const char* name) -> int64_t {
                const auto* value = field(item, name, MPV_FORMAT_INT64);
                return value ? value->u.int64 : 0;
            };
            const auto* selected = field(item, "selected", MPV_FORMAT_FLAG);
            if (!art || !art->u.flag) {
                video.push_back({number("id"), static_cast<int>(number("demux-h")),
                                 number("hls-bitrate"), selected && selected->u.flag});
            }
            continue;
        }
        if (track.type != L"audio" && track.type != L"sub") continue;
        if (const auto* id = field(item, "id", MPV_FORMAT_INT64)) track.id = id->u.int64;
        if (const auto* selected = field(item, "selected", MPV_FORMAT_FLAG)) track.selected = selected->u.flag != 0;
        if (const auto* channels = field(item, "demux-channel-count", MPV_FORMAT_INT64)) {
            track.channels = channel_label(channels->u.int64);
        }
        track.lang = text_field(item, "lang");
        track.title = text_field(item, "title");
        if (track.title.empty()) {
            track.title = track.lang.empty() ? std::format(L"Дорожка {}", track.id) : track.lang;
        }
        auto& destination = track.type == L"audio" ? state_.audio_tracks : state_.sub_tracks;
        destination.push_back(std::move(track));
    }
    if (hls_tracks_.size() > 1) {
        video = hls_tracks_;
        const auto best = std::max_element(video.begin(), video.end(),
            [](const auto& a, const auto& b) { return a.bitrate < b.bitrate; });
        const int64_t selected = stream_bitrate_ > 0 ? stream_bitrate_ : best->bitrate;
        for (auto& track : video) track.selected = track.bitrate == selected;
    }
    state_.qualities = quality_options(stream_.variants, stream_.url, video);
}

void MpvEngine::refresh_chapters() {
    state_.chapters.clear();
    const NodeProperty chapters(mpv_, "chapter-list");
    for (const auto& item : chapters.elements()) {
        const auto* time = field(item, "time", MPV_FORMAT_DOUBLE);
        if (!time || !std::isfinite(time->u.double_)) continue;
        state_.chapters.push_back({time->u.double_, text_field(item, "title")});
    }
}

bool MpvEngine::update_cache_ranges(const mpv_node* cache) {
    std::vector<CacheRange> ranges;
    const auto* entries = cache ? field(*cache, "seekable-ranges", MPV_FORMAT_NODE_ARRAY) : nullptr;
    if (entries && entries->u.list) {
        const auto& list = *entries->u.list;
        for (int i = 0; i < list.num; ++i) {
            const auto* start = field(list.values[i], "start", MPV_FORMAT_DOUBLE);
            const auto* end = field(list.values[i], "end", MPV_FORMAT_DOUBLE);
            if (!start || !end || !std::isfinite(start->u.double_) ||
                !std::isfinite(end->u.double_) || end->u.double_ <= start->u.double_) continue;
            ranges.push_back({start->u.double_, end->u.double_});
        }
    }

    // mpv can return overlapping ranges in any order. Paint their union once
    // so overlapping data never makes the translucent indicator brighter.
    std::ranges::sort(ranges, {}, &CacheRange::start);
    size_t merged = 0;
    for (const auto range : ranges) {
        if (merged && range.start <= ranges[merged - 1].end) {
            ranges[merged - 1].end = std::max(ranges[merged - 1].end, range.end);
        } else {
            ranges[merged++] = range;
        }
    }
    ranges.resize(merged);
    if (ranges == state_.cache_ranges) return false;
    state_.cache_ranges = std::move(ranges);
    return true;
}

void MpvEngine::log_disk_cache() {
    if (!log_disk_cache_pending_ || !log_stream_.is_open()) return;
    log_disk_cache_pending_ = false;
    const NodeProperty cache(mpv_, "demuxer-cache-state");
    if (!cache.get()) {
        log_stream_ << "[warn] Network cache state unavailable\n" << std::flush;
        return;
    }
    const auto* bytes = field(*cache.get(), "file-cache-bytes", MPV_FORMAT_INT64);
    if (bytes && bytes->u.int64 >= 0) {
        log_stream_ << "[info] Network disk cache active (" << bytes->u.int64 << " bytes)\n" << std::flush;
    } else {
        log_stream_ << "[warn] Network disk cache unavailable for this stream\n" << std::flush;
    }
}
