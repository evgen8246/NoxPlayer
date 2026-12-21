#ifdef NDEBUG
#undef NDEBUG
#endif

#include "media_import.hpp"
#include "media_inputs.hpp"
#include "playlist_model.hpp"
#include <cassert>
#include <chrono>
#include <fstream>

namespace fs = std::filesystem;

int main() {
    const auto dir = fs::temp_directory_path() /
        ("player-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directory(dir)) return 1;
    fs::create_directory(dir / "nested.mp4");
    for (const auto* name : {"10.mp4", "2.MKV", "01.mov", "subs.srt", "nested.mp4/3.mp4",
                             "1234567890123456789012345.ts"}) {
        std::ofstream(dir / name).put('x');
    }
    const media::Paths expected{"first.audio", dir / "01.mov", dir / "2.MKV", dir / "10.mp4",
                                dir / "1234567890123456789012345.ts", "last.avi"};
    const auto result = media::expand({"first.audio", dir, "last.avi"});
    {
        std::stop_source cancellation;
        cancellation.request_stop();
        assert(media::expand({dir}, cancellation.get_token()).empty());

        std::mutex mutex;
        std::condition_variable signal;
        unsigned notifications = 0;
        media::ImportWorker worker;

        worker.submit({"discarded"}, true);
        worker.submit({dir}, false);
        worker.submit({"next.mkv"}, true);
        worker.start([&] {
            std::lock_guard lock(mutex);
            ++notifications;
            signal.notify_one();
        });
        auto wait_for = [&](unsigned count) {
            std::unique_lock lock(mutex);
            return signal.wait_for(lock, std::chrono::seconds(5), [&] { return notifications >= count; });
        };
        assert(wait_for(2));
        auto imported = worker.take_ready();
        assert(imported.size() == 2);
        assert(!imported[0].append && imported[0].files == media::expand({dir}));
        assert(imported[1].append && imported[1].files == media::Paths{"next.mkv"});

        worker.submit({"discarded-ready.mkv"}, true);
        assert(wait_for(3));
        worker.cancel();
        assert(worker.take_ready().empty());
        worker.shutdown();
    }
    fs::remove_all(dir);
    assert(result == expected);
    PlaylistModel queue;
    queue.set_files({L"a", L"b"});
    assert(queue.next());
    queue.append_files({L"", L"c"});
    assert(queue.current_path() == L"b" && queue.size() == 3);
    assert(queue.remove_at(0) && queue.current_path() == L"b");
    assert(queue.next() && !queue.next() && queue.current_path() == L"c");
    queue.clear();
    assert(!queue.current_path() && !queue.prev());
}
