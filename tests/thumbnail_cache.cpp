#ifdef NDEBUG
#undef NDEBUG
#endif

#include "thumb_cache.hpp"
#include "thumbnail_request.hpp"

#include <cassert>
#include <limits>

static ThumbFramePtr frame(int64_t bucket) {
    auto value = std::make_shared<ThumbFrame>();
    value->bucket_sec = bucket;
    return value;
}

int main() {
    assert(!supports_thumbnails(L""));
    assert(!supports_thumbnails(L"http://example.org/a.mkv"));
    assert(!supports_thumbnails(L"HTTPS://example.org/master.m3u8"));
    assert(supports_thumbnails(LR"(C:\Видео\Фильм.mkv)"));
    assert(ThumbnailRequest::at(9.9).bucket == 5);
    assert(ThumbnailRequest::at(9.9, 0).bucket == 9);
    assert(ThumbnailRequest::at(-0.2).seconds == 0);
    assert(ThumbnailRequest::at(std::numeric_limits<double>::infinity()).seconds == 0);
    assert(ThumbnailRequest::at(0x1p63).bucket == 0);

    ThumbCache cache(2);
    cache.put(frame(0));
    cache.put(frame(5));
    auto retained = cache.get(0);
    cache.put(frame(10));
    assert(!cache.get(5) && cache.get(0) == retained);
    auto replacement = frame(0);
    cache.put(replacement);
    assert(cache.get(0) == replacement);
    cache.put(nullptr);
    cache.put(frame(-1));
    assert(cache.get(10) && !cache.get(-1));
    cache.clear();
    assert(!cache.get(0) && !cache.get(10) && retained && retained->bucket_sec == 0);

    ThumbCache smallest(0);
    smallest.put(frame(1));
    smallest.put(frame(2));
    assert(smallest.get(2) && !smallest.get(1));
}
