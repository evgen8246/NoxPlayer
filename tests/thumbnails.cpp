#include "thumb_generator.hpp"

#include <chrono>
#include <condition_variable>
#include <iostream>

using namespace std::chrono_literals;

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) return 1;
    std::mutex mutex;
    std::condition_variable ready;
    unsigned notifications = 0;
    ThumbGenerator thumbnails;
    thumbnails.set_ready_callback([&] {
        std::lock_guard lock(mutex);
        ++notifications;
        ready.notify_one();
    });

    auto decode = [&](const wchar_t* path, unsigned expected) {
        thumbnails.set_media(path);
        if (thumbnails.try_get_cached(1.0)) return false;
        thumbnails.request_thumbnail(1.0);

        std::unique_lock lock(mutex);
        if (!ready.wait_for(lock, 8s, [&] { return notifications >= expected; })) return false;
        lock.unlock();
        const auto frame = thumbnails.try_get_cached(1.0);
        return frame && frame->width == 240 && frame->height == 240 &&
               frame->bgra.size() == 240 * 240 * 4;
    };

    if (!decode(argv[1], 1) || !decode(argv[2], 2)) {
        std::cerr << "Thumbnail decode or media cache reset failed.\n";
        return 2;
    }
    thumbnails.request_thumbnail(0.0, 1);
    thumbnails.shutdown();
    return 0;
}
