#include "playback_queue.hpp"

#include <utility>

void PlaybackQueue::start(std::function<void()> notify) {
    imports_.start(std::move(notify));
}

void PlaybackQueue::shutdown() {
    imports_.shutdown();
}

void PlaybackQueue::open(const std::vector<std::wstring>& paths, bool append) {
    submit(paths, append, false);
}

void PlaybackQueue::open_launch(const std::vector<std::wstring>& paths, uint64_t now_ms) {
    // Explorer starts one process per selected file.
    constexpr uint64_t burst_ms = 1000;
    const bool append = last_launch_ms_ != 0 && now_ms - last_launch_ms_ < burst_ms;
    last_launch_ms_ = now_ms;
    submit(paths, append, append);
}

void PlaybackQueue::submit(const std::vector<std::wstring>& paths, bool append, bool skip_duplicates) {
    imports_.submit(media::resolve_inputs(paths), append, skip_duplicates);
}

PlaylistBatch PlaybackQueue::open_url(const std::wstring& url) {
    imports_.cancel();
    return media::prepare_import({url}, false);
}

void PlaybackQueue::clear() {
    imports_.cancel();
    playlist_.clear();
}

std::deque<PlaylistBatch> PlaybackQueue::take_ready() {
    return imports_.take_ready();
}

PlaylistChange PlaybackQueue::apply(PlaylistBatch batch) {
    return playlist_.apply(std::move(batch));
}

bool PlaybackQueue::select(size_t index) {
    return playlist_.select(index);
}

bool PlaybackQueue::next() {
    return playlist_.next();
}

bool PlaybackQueue::previous() {
    return playlist_.prev();
}
