#ifdef NDEBUG
#undef NDEBUG
#endif

#include "media_import.hpp"
#include "media_inputs.hpp"
#include "playlist_model.hpp"
#include "playback_queue.hpp"
#include "playlist_viewport.hpp"
#include <cassert>
#include <chrono>
#include <fstream>

namespace fs = std::filesystem;

int main() {
    assert(media::dialog_selection(L"").empty());
    assert(media::dialog_selection(L"one.mp4") == std::vector<std::wstring>{L"one.mp4"});
    const auto selected = media::dialog_selection(L"folder\0first file.mkv\0second.mp4\0");
    assert(selected.size() == 2);
    assert(selected[0] == (fs::path("folder") / "first file.mkv").wstring());
    assert(selected[1] == (fs::path("folder") / "second.mp4").wstring());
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
        assert(!imported[0].append && imported[0].items.size() == 4 && imported[0].items[1].title == L"2.MKV");
        assert(imported[1].append && imported[1].items.size() == 1 && imported[1].items.front().path == L"next.mkv");

        worker.submit({"discarded-ready.mkv"}, true);
        assert(wait_for(3));
        worker.cancel();
        assert(worker.take_ready().empty());
        worker.shutdown();
    }
    {
        PlaylistModel model;
        const auto target = dir / "10.mp4";
        assert(model.apply(media::prepare_import({target}, false)) == PlaylistChange::OpenCurrent);
        assert(model.size() == 4 && model.current_index() == 2 && model.current()->path == target.wstring());
        auto duplicate = media::prepare_import({target}, true);
        duplicate.skip_duplicates = true;
        assert(model.apply(std::move(duplicate)) == PlaylistChange::Unchanged);
        assert(model.size() == 4 && model.current_index() == 2);
        media::Paths aliases{dir / "." / "10.mp4"};
#ifdef _WIN32
        aliases.push_back(dir / "10.MP4");
#endif
        auto path_aliases = media::prepare_import(aliases, true);
        path_aliases.skip_duplicates = true;
        assert(model.apply(std::move(path_aliases)) == PlaylistChange::Unchanged);

        const auto new_file = dir / "new.mp4";
        auto repeated = media::prepare_import({target, new_file, new_file}, true);
        repeated.skip_duplicates = true;
        PlaylistModel empty;
        assert(empty.apply(repeated) == PlaylistChange::OpenCurrent);
        assert(empty.size() == 2 && empty.current()->path == target.wstring());

        auto copy = model;
        assert(copy.apply(std::move(repeated)) == PlaylistChange::Appended);
        assert(copy.size() == 5 && copy.current_index() == 2);
        assert(copy.next() && copy.next() && copy.current()->path == new_file.wstring());

        const std::wstring url_upper = L"https://example.org/Clip.mp4";
        const std::wstring url_lower = L"https://example.org/clip.mp4";
        auto streams = media::prepare_import({url_upper, url_lower, url_upper}, true);
        streams.skip_duplicates = true;
        empty.clear();
        assert(empty.apply(std::move(streams)) == PlaylistChange::OpenCurrent);
        assert(empty.size() == 2 && empty.next() && empty.current()->path == url_lower);
        assert(model.apply(media::prepare_import({target}, true)) == PlaylistChange::Appended);
        assert(model.size() == 5 && model.current_index() == 2);
        assert(model.apply(media::prepare_import({}, false)) == PlaylistChange::EmptyInput);
        assert(model.size() == 5 && model.current()->path == target.wstring());

        const auto upper = dir / "Clip.mp4";
        const auto lower = dir / "clip.mp4";
        std::ofstream(upper).put('x');
        if (!fs::exists(lower)) {
            std::ofstream(lower).put('y');
            model.apply(media::prepare_import({lower}, false));
            assert(model.size() == 6 && model.current()->path == lower.wstring());
            fs::remove(lower);
        } else {
            model.apply(media::prepare_import({lower}, false));
            assert(model.size() == 5 && model.current()->path == upper.wstring());
        }
        fs::remove(upper);

        const auto explicit_file = dir / "clip.custom";
        std::ofstream(explicit_file).put('x');
        model.apply(media::prepare_import({explicit_file}, false));
        assert(model.size() == 1 && model.current()->path == explicit_file.wstring());
        model.clear();
        assert(model.apply(media::prepare_import({target}, true)) == PlaylistChange::OpenCurrent);
        assert(model.size() == 1 && model.current_index() == 0);
        std::stop_source stop;
        stop.request_stop();
        assert(media::prepare_import({target}, false, stop.get_token()).items.empty());
        const std::wstring url = L"https://example.org/a.mkv?x=1";
        const auto inputs = media::resolve_inputs({L"relative.mkv", url});
        assert(inputs.front().is_absolute() && inputs.back().wstring() == url);
    }
    {
        PlaybackQueue playback;
        const std::wstring first = L"https://example.org/first.mp4";
        const std::wstring next = L"https://example.org/next.mp4";
        playback.open_launch({first}, 1000);
        playback.open_launch({first, next}, 1999);

        std::mutex mutex;
        std::condition_variable signal;
        unsigned notifications = 0;
        playback.start([&] {
            std::lock_guard lock(mutex);
            ++notifications;
            signal.notify_one();
        });
        const auto wait_for = [&](unsigned count) {
            std::unique_lock lock(mutex);
            return signal.wait_for(lock, std::chrono::seconds(5), [&] {
                return notifications >= count;
            });
        };
        assert(wait_for(2));
        auto batches = playback.take_ready();
        assert(batches.size() == 2);
        assert(playback.apply(std::move(batches[0])) == PlaylistChange::OpenCurrent);
        assert(playback.apply(std::move(batches[1])) == PlaylistChange::Appended);
        assert(playback.model().size() == 2);

        playback.open_launch({next}, 2999);
        assert(wait_for(3));
        batches = playback.take_ready();
        assert(batches.size() == 1);
        assert(playback.apply(std::move(batches.front())) == PlaylistChange::OpenCurrent);
        assert(playback.model().size() == 1 && playback.model().current()->path == next);

        playback.open({next}, true);
        assert(wait_for(4));
        assert(playback.apply(playback.open_url(first)) == PlaylistChange::OpenCurrent);
        assert(playback.take_ready().empty() && playback.model().current()->path == first);

        playback.open({next}, true);
        assert(wait_for(5));
        playback.clear();
        assert(playback.take_ready().empty() && playback.model().empty());
        playback.shutdown();
    }
    fs::remove_all(dir);
    assert(result == expected);
    PlaylistModel queue;
    queue.apply(media::prepare_import({L"a", L"b"}, false));
    assert(queue.next());
    queue.apply(media::prepare_import({L"", L"c"}, true));
    assert(queue.current()->path == L"b" && queue.size() == 3);
    assert(queue.prev() && queue.current()->path == L"a" && !queue.prev());
    assert(queue.next() && queue.current()->path == L"b");
    assert(queue.next() && !queue.next() && queue.current()->path == L"c");
    queue.clear();
    assert(!queue.current() && !queue.prev());

    queue.apply(media::prepare_import({L"", L"https://example.org/episode.m3u8?token=test", L"folder/next.mkv"}, false));
    assert(queue.current()->remote && queue.current()->title == L"episode.m3u8");
    assert(queue.next() && !queue.current()->remote && queue.current()->title == L"next.mkv");
    assert(!queue.next() && queue.prev() && queue.current_index() == 0);

    const PlaylistViewport partial(78, 146, 100000, 48);
    assert(partial.first() == 1 && partial.end() == 4);
    assert(partial.row_top(1) == 64 && partial.hit_test(78) == 1);
    assert(!partial.hit_test(77) && !partial.hit_test(146));
    assert(partial.hit_test(98) == 2 && partial.hit_test(145) == 3);
    const PlaylistViewport end(78, 146, 4, 500);
    assert(end.scroll() == 68 && end.first() == 2 && end.end() == 4);
    assert(!PlaylistViewport(78, 146, 1, 0).hit_test(112));
    assert(!PlaylistViewport(78, 146, 0, 0).hit_test(78));
}
