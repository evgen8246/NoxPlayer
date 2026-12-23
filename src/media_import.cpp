#include "media_import.hpp"
#include "http_media_url.hpp"

#include <cwchar>
#include <utility>

namespace media {

ImportWorker::~ImportWorker() {
    shutdown();
}

void ImportWorker::start(std::function<void()> notify) {
    if (worker_.joinable() || stopping_) return;
    worker_ = std::thread([this, notify = std::move(notify)] { run(notify); });
}

void ImportWorker::submit(Paths paths, bool append) {
    if (paths.empty()) return;
    {
        std::lock_guard lock(mutex_);
        if (stopping_) return;
        if (!append) reset_locked();
        pending_.push_back({std::move(paths), append, generation_.get_token()});
    }
    changed_.notify_one();
}

std::deque<ImportResult> ImportWorker::take_ready() {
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

        auto files = expand(request.paths, request.token);
        size_t selected_index = 0;
        if (!request.append && files.size() == 1 &&
            !request.token.stop_requested() &&
            !parse_http_media_url(files.front().wstring())) {
            const auto parent = files.front().parent_path();
            if (!parent.empty()) {
                auto siblings = expand({parent}, request.token);
                if (!request.token.stop_requested() && siblings.size() > 1) {
                    const auto target = files.front().wstring();
                    for (size_t i = 0; i < siblings.size(); ++i) {
#ifdef _WIN32
                        if (_wcsicmp(siblings[i].c_str(), target.c_str()) == 0) {
#else
                        if (siblings[i].wstring() == target) {
#endif
                            selected_index = i;
                            break;
                        }
                    }
                    files = std::move(siblings);
                }
            }
        }
        {
            std::lock_guard lock(mutex_);
            if (request.token.stop_requested()) continue;
            ready_.push_back({std::move(files), request.append, selected_index});
        }
        if (notify) notify();
    }
}

}
