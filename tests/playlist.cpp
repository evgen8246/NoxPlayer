#ifdef NDEBUG
#undef NDEBUG
#endif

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
