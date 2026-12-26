#include "media_import.hpp"

#include <utility>

namespace media {

ImportWorker::~ImportWorker() {
    shutdown();
}

void ImportWorker::start(std::function<void()> notify) {
    if (worker_.joinable() || stopping_) return;
    worker_ = std::thread([this, notify = std::move(notify)] { run(notify); });
}

void ImportWorker::submit(Paths paths, bool append, bool skip_duplicates) {
    if (paths.empty()) return;
    {
        std::lock_guard lock(mutex_);
        if (stopping_) return;
        if (!append) reset_locked();
        pending_.push_back({std::move(paths), append, skip_duplicates, generation_.get_token()});
    }
    changed_.notify_one();
}

std::deque<PlaylistBatch> ImportWorker::take_ready() {
    std::lock_guard lock(mutex_);
    return std::exchange(ready_, {});
}

void ImportWorker::reset_locked() {
    generation_.request_stop();
    pending_.clear();
    ready_.clear();
    generation_ = std::stop_source{};
}

void ImportWorker::cancel() {
    std::lock_guard lock(mutex_);
    reset_locked();
}

void ImportWorker::shutdown() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        generation_.request_stop();
        pending_.clear();
        ready_.clear();
    }
    changed_.notify_one();
    if (worker_.joinable()) worker_.join();
}

void ImportWorker::run(const std::function<void()>& notify) {
    for (;;) {
        Request request;
        {
            std::unique_lock lock(mutex_);
            changed_.wait(lock, [this] { return stopping_ || !pending_.empty(); });
            if (stopping_) return;
            request = std::move(pending_.front());
            pending_.pop_front();
        }

        auto batch = prepare_import(request.paths, request.append, request.token);
        batch.skip_duplicates = request.skip_duplicates;
        {
            std::lock_guard lock(mutex_);
            if (request.token.stop_requested()) continue;
            ready_.push_back(std::move(batch));
        }
        if (notify) notify();
    }
}

}
