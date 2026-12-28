#pragma once

#include <cstdint>

#include "media_import.hpp"

// Owns the queue and arbitrates imports on the UI thread.
class PlaybackQueue {
public:
    void start(std::function<void()> notify);
    void shutdown();

    void open(const std::vector<std::wstring>& paths, bool append = false);
    void open_launch(const std::vector<std::wstring>& paths, uint64_t now_ms);
    PlaylistBatch open_url(const std::wstring& url);
    void clear();
    std::deque<PlaylistBatch> take_ready();

    PlaylistChange apply(PlaylistBatch batch);
    bool select(size_t index);
    bool next();
    bool previous();
    const PlaylistModel& model() const { return playlist_; }

private:
    void submit(const std::vector<std::wstring>& paths, bool append, bool skip_duplicates);

    PlaylistModel playlist_;
    media::ImportWorker imports_;
    uint64_t last_launch_ms_ = 0;
};
