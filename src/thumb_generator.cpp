#include "thumb_generator.hpp"
#include "thumb_decoder.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <utility>

using Microsoft::WRL::ComPtr;

namespace {

struct ComApartmentGuard {
    HRESULT hr = E_FAIL;
    ComApartmentGuard() { hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED); }
    ~ComApartmentGuard() {
        if (SUCCEEDED(hr)) CoUninitialize();
    }
};

} // namespace

void ThumbGenerator::start(std::function<void()> notify_ready) {
    if (worker_.joinable() || stop_.load(std::memory_order_relaxed)) return;
    worker_ = std::thread([this, notify_ready = std::move(notify_ready)] {
        worker_loop(notify_ready);
    });
}

ThumbGenerator::~ThumbGenerator() {
    shutdown();
}

void ThumbGenerator::shutdown() {
    {
        std::lock_guard lock(mtx_);
        stop_.store(true, std::memory_order_release);
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void ThumbGenerator::refresh_ffmpeg_status_locked() {
    ffmpeg_path_.clear();

    std::wstring buf(32768, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (len == 0 || len >= buf.size()) return;
    buf.resize(len);

    const size_t slash = buf.find_last_of(L"\\/");
    if (slash == std::wstring::npos) return;
    buf.resize(slash + 1);
    buf += L"ffmpeg.exe";

    const DWORD attrs = GetFileAttributesW(buf.c_str());
    if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_DIRECTORY) == 0) {
        ffmpeg_path_ = std::move(buf);
    }
}

void ThumbGenerator::set_media(std::wstring_view path) {
    std::lock_guard lock(mtx_);
    ++media_generation_;
    pending_.reset();
    cache_.clear();
    media_path_.clear();
    ffmpeg_path_.clear();
    if (!supports_thumbnails(path)) return;
    media_path_.assign(path);
    refresh_ffmpeg_status_locked();
}

ThumbFramePtr ThumbGenerator::try_get_cached(double seconds, int64_t bucket_step_sec) {
    std::lock_guard lock(mtx_);
    return cache_.get(ThumbnailRequest::at(seconds, bucket_step_sec).bucket);
}

void ThumbGenerator::request_thumbnail(double seconds, int64_t bucket_step_sec) {
    std::lock_guard lock(mtx_);
    if (ffmpeg_path_.empty() || stop_.load(std::memory_order_relaxed)) return;
    const auto request = ThumbnailRequest::at(seconds, bucket_step_sec);
    if (cache_.get(request.bucket)) return;
    pending_ = request;
    cv_.notify_one();
}

void ThumbGenerator::worker_loop(const std::function<void()>& notify_ready) {
    ComApartmentGuard com_guard;
    ComPtr<IWICImagingFactory> wic_factory;
    const HRESULT wic_hr = SUCCEEDED(com_guard.hr)
        ? CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                           IID_PPV_ARGS(&wic_factory))
        : com_guard.hr;
    if (FAILED(wic_hr) || !wic_factory) {
        return;
    }

    while (!stop_.load(std::memory_order_acquire)) {
        std::wstring media_path;
        std::wstring ffmpeg_path;
        ThumbnailRequest request{};
        uint64_t generation = 0;

        {
            std::unique_lock lock(mtx_);
            cv_.wait(lock, [this]() {
                return stop_.load(std::memory_order_acquire) || pending_.has_value();
            });
            if (stop_.load(std::memory_order_acquire)) break;

            request = *pending_;
            pending_.reset();
            if (cache_.get(request.bucket)) continue;
            media_path = media_path_;
            ffmpeg_path = ffmpeg_path_;
            generation = media_generation_;
        }

        if (stop_.load(std::memory_order_acquire)) break;
        auto frame = decode_thumbnail(ffmpeg_path, media_path, request.seconds, request.bucket,
                                      wic_factory.Get(), stop_);
        if (stop_.load(std::memory_order_acquire) || !frame.has_value()) continue;

        auto shared = std::make_shared<const ThumbFrame>(std::move(*frame));
        bool still_same_media = false;
        {
            std::lock_guard lock(mtx_);
            if (generation == media_generation_) {
                cache_.put(shared);
                still_same_media = true;
            }
        }

        if (still_same_media && !stop_.load(std::memory_order_acquire) && notify_ready) {
            notify_ready();
        }
    }
}
