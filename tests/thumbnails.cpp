#include "thumb_generator.hpp"
#include "thumb_decoder.hpp"
#include "home_frame_loader.hpp"

#include <chrono>
#include <condition_variable>
#include <iostream>

using namespace std::chrono_literals;

int wmain(int argc, wchar_t** argv) {
    if (argc != 3 && argc != 4) return 1;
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

    HomeFrameLoader cards;
    const auto notify = [&] {
        std::lock_guard lock(mutex);
        ready.notify_one();
    };
    const RecentVideo first{argv[1], 1.0, 16.0};
    const RecentVideo second{argv[2], 2.0, 16.0};
    cards.request({first, second}, notify);
    cards.cancel();
    cards.request({second}, notify);
    std::vector<HomeFrameLoader::Result> frames;
    {
        std::unique_lock lock(mutex);
        if (!ready.wait_for(lock, 8s, [&] {
            frames = cards.take_ready();
            return !frames.empty();
        })) {
            std::cerr << "Timed out waiting for a recent video frame.\n";
            return 3;
        }
    }
    if (frames.size() != 1 || frames.front().path != second.path ||
        !frames.front().pixels || frames.front().pixels->bgra.empty()) {
        std::cerr << "Unexpected frame after replacing home requests.\n";
        return 4;
    }
    cards.request({first, second}, notify);
    cards.shutdown();
    if (!cards.take_ready().empty()) return 5;
    if (argc == 4) {
        ThumbDecoder decoder;
        const std::atomic_bool stop{false};
        for (const double seconds : {4.0, 1.0, 5.0, 4.0}) {
            const auto frame = decoder.decode(argv[3], seconds, 0, stop);
            if (!frame || frame->bgra.empty()) return 6;
            const size_t center = (frame->height / 2 * frame->width + frame->width / 2) * 4;
            const int brightness = frame->bgra[center];
            if ((seconds < 2.0 && brightness > 20) || (seconds > 2.0 && brightness < 220)) {
                std::cerr << "Thumbnail does not match the requested position.\n";
                return 7;
            }
        }
    }
    return 0;
}
