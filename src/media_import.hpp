#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <stop_token>
#include <thread>

#include "media_inputs.hpp"

namespace media {

struct ImportResult {
    Paths files;
    bool append;
    size_t selected_index = 0;
};

// The window submits and consumes requests. The worker only enumerates paths.
class ImportWorker {
public:
    ~ImportWorker();
    void start(std::function<void()> notify);
    void submit(Paths paths, bool append);
    std::deque<ImportResult> take_ready();
    void cancel();
    void shutdown();

private:
    struct Request {
        Paths paths;
        bool append;
        std::stop_token token;
    };

    void reset_locked();
    void run(const std::function<void()>& notify);

    std::mutex mutex_;
    std::condition_variable changed_;
    std::deque<Request> pending_;
    std::deque<ImportResult> ready_;
    std::stop_source generation_;
    bool stopping_ = false;
    std::thread worker_;
};

}
