#include "thumb_generator.hpp"
#include "thumb_decoder.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>

using Microsoft::WRL::ComPtr;

namespace {

struct ComApartmentGuard {
    HRESULT hr = E_FAIL;
    ComApartmentGuard() { hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED); }
    ~ComApartmentGuard() {
        if (SUCCEEDED(hr)) CoUninitialize();
    }
};

int64_t to_bucket(double seconds, int64_t step) {
    if (step <= 0) step = 1;
    if (!std::isfinite(seconds) || seconds < 0.0 || seconds >= 0x1p63) return 0;
    return (static_cast<int64_t>(std::floor(seconds)) / step) * step;
}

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
    ffmpeg_status_ = FfmpegStatus::Missing;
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
        ffmpeg_status_ = FfmpegStatus::Available;
    }
}

void ThumbGenerator::set_media(std::wstring_view path) {
    std::lock_guard lock(mtx_);
    media_path_.assign(path);
    ++media_generation_;
    has_pending_ = false;
    pending_bucket_ = -1;
    is_local_file_ = !media_path_.empty() &&
                     media_path_.find(L"://") == std::wstring::npos;
    cache_.clear();
    refresh_ffmpeg_status_locked();
}

ThumbFramePtr ThumbGenerator::try_get_cached(double seconds, int64_t bucket_step_sec) {
    std::lock_guard lock(mtx_);
    return cache_.get(to_bucket(seconds, bucket_step_sec));
}

void ThumbGenerator::request_thumbnail(double seconds, int64_t bucket_step_sec) {
    std::lock_guard lock(mtx_);
    if (!is_local_file_ || ffmpeg_status_ != FfmpegStatus::Available) return;
    const int64_t bucket = to_bucket(seconds, bucket_step_sec);
    if (cache_.get(bucket)) return;

    pending_sec_ = std::max(0.0, seconds);
    pending_bucket_ = bucket;
    has_pending_ = true;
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
        double sec = 0.0;
        int64_t bucket = -1;
        uint64_t generation = 0;

        {
            std::unique_lock lock(mtx_);
            cv_.wait(lock, [this]() {
                return stop_.load(std::memory_order_acquire) || has_pending_;
            });
            if (stop_.load(std::memory_order_acquire)) break;

            has_pending_ = false;
            if (!is_local_file_ || ffmpeg_status_ != FfmpegStatus::Available) continue;
            media_path = media_path_;
            ffmpeg_path = ffmpeg_path_;
            sec = pending_sec_;
            bucket = pending_bucket_;
            if (cache_.get(bucket)) continue;
            generation = media_generation_;
        }

        if (stop_.load(std::memory_order_acquire)) break;
        auto frame = decode_thumbnail(ffmpeg_path, media_path, sec, bucket, wic_factory.Get(), stop_);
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
