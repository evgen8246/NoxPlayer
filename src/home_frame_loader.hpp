#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

#include "recent.hpp"
#include "thumb_cache.hpp"

class HomeFrameLoader {
public:
    struct Result {
        std::wstring path;
        ThumbFramePtr pixels;
    };

    ~HomeFrameLoader();
    void request(std::vector<RecentVideo> items, std::function<void()> notify);
    void cancel();
    void shutdown();
    std::vector<Result> take_ready();

private:
    void run();

    std::mutex mutex_;
    std::condition_variable changed_;
    std::vector<RecentVideo> pending_;
    std::function<void()> notify_;
    std::vector<Result> ready_;
    std::atomic_bool cancelled_{false};
    bool stopping_ = false;
    std::thread worker_;
};
