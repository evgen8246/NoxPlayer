#pragma once

#include "media_request.hpp"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>

std::vector<VideoTrack> parse_hls_variants(std::string_view manifest);
bool is_hls_url(std::wstring_view url);

// Reads master playlists away from the window thread.
class HlsLoader {
public:
    ~HlsLoader();
    void request(MediaOpenRequest request, std::function<void()> wake);
    void cancel();
    void stop();
    std::optional<std::vector<VideoTrack>> take_result();

private:
    void run(std::function<void()> wake);

    std::mutex mutex_;
    std::condition_variable changed_;
    std::thread worker_;
    std::optional<MediaOpenRequest> pending_;
    std::optional<std::vector<VideoTrack>> result_;
    uint64_t generation_ = 0;
    bool stopping_ = false;
};
