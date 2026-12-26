#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>

#include "playlist_import.hpp"

namespace media {

// Owns scheduling and cancellation. Only the consumer updates the playlist.
class ImportWorker {
public:
    ~ImportWorker();
    void start(std::function<void()> notify);
    void submit(Paths paths, bool append, bool skip_duplicates = false);
    std::deque<PlaylistBatch> take_ready();
    void cancel();
    void shutdown();

private:
    struct Request {
        Paths paths;
        bool append;
        bool skip_duplicates;
        std::stop_token token;
    };

    void reset_locked();
    void run(const std::function<void()>& notify);

    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Request> pending_;
    std::deque<PlaylistBatch> ready_;
    std::stop_source generation_;
    bool stopping_ = false;
    std::thread worker_;
};

}
