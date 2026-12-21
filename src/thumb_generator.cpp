#include "thumb_generator.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <format>
#include <vector>

using Microsoft::WRL::ComPtr;

namespace {

struct ComApartmentGuard {
    HRESULT hr = E_FAIL;
    ComApartmentGuard() { hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED); }
    ~ComApartmentGuard() {
        if (SUCCEEDED(hr)) CoUninitialize();
    }
};

struct UniqueHandle {
    HANDLE h = nullptr;
    UniqueHandle() = default;
    explicit UniqueHandle(HANDLE handle) : h(handle) {}
    ~UniqueHandle() { reset(); }
    UniqueHandle(const UniqueHandle&) = delete;
    UniqueHandle& operator=(const UniqueHandle&) = delete;
    void reset(HANDLE next = nullptr) {
        if (h && h != INVALID_HANDLE_VALUE) {
            CloseHandle(h);
        }
        h = next;
    }
    HANDLE get() const { return h; }
    explicit operator bool() const { return h && h != INVALID_HANDLE_VALUE; }
};

std::wstring quote_win_arg(std::wstring_view arg) {
    std::wstring out;
    out.reserve(arg.size() + 2);
    out.push_back(L'"');
    size_t backslashes = 0;
    for (wchar_t ch : arg) {
        if (ch == L'\\') {
            ++backslashes;
        } else if (ch == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            out.push_back(ch);
            backslashes = 0;
        }
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

int64_t to_bucket(double seconds, int64_t step) {
    if (step <= 0) step = 1;
    if (!std::isfinite(seconds) || seconds < 0.0 || seconds >= 0x1p63) return 0;
    return (static_cast<int64_t>(std::floor(seconds)) / step) * step;
}

std::optional<ThumbFrame> decode_png_bytes_with_wic(
    const std::vector<uint8_t>& png_bytes,
    int64_t bucket_sec,
    IWICImagingFactory* wic_factory)
{
    if (!wic_factory || png_bytes.empty()) return std::nullopt;

    ComPtr<IWICStream> stream;
    if (FAILED(wic_factory->CreateStream(&stream)) || !stream) return std::nullopt;
    if (FAILED(stream->InitializeFromMemory(
            const_cast<BYTE*>(png_bytes.data()),
            static_cast<DWORD>(png_bytes.size())))) {
        return std::nullopt;
    }

    ComPtr<IWICBitmapDecoder> decoder;
    if (FAILED(wic_factory->CreateDecoderFromStream(
            stream.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &decoder)) || !decoder) {
        return std::nullopt;
    }

    ComPtr<IWICBitmapFrameDecode> frame;
    if (FAILED(decoder->GetFrame(0, &frame)) || !frame) return std::nullopt;

    UINT w = 0, h = 0;
    if (FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 1024 || h > 1024) {
        return std::nullopt;
    }

    ComPtr<IWICFormatConverter> converter;
    if (FAILED(wic_factory->CreateFormatConverter(&converter)) || !converter) return std::nullopt;
    if (FAILED(converter->Initialize(
            frame.Get(),
            GUID_WICPixelFormat32bppPBGRA,
            WICBitmapDitherTypeNone,
            nullptr,
            0.0,
            WICBitmapPaletteTypeCustom))) {
        return std::nullopt;
    }

    const UINT stride = w * 4;
    ThumbFrame out;
    out.width = static_cast<int>(w);
    out.height = static_cast<int>(h);
    out.bucket_sec = bucket_sec;
    out.bgra.resize(static_cast<size_t>(stride) * h);

    if (FAILED(converter->CopyPixels(
            nullptr, stride, static_cast<UINT>(out.bgra.size()), out.bgra.data()))) {
        return std::nullopt;
    }

    return out;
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

    std::wstring buf(MAX_PATH, L'\0');
    const DWORD len = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
    if (len == 0) return;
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

static std::wstring build_ffmpeg_command(const std::wstring& ffmpeg_path,
                                                  const std::wstring& media_path,
                                                  double sec) {
    return std::format(
        L"{} -nostdin -v error -ss {:.2f} -i {} -frames:v 1 "
        L"-vf \"scale=240:-2:flags=lanczos\" -f image2pipe -vcodec png -",
        quote_win_arg(ffmpeg_path),
        std::max(0.0, sec),
        quote_win_arg(media_path)
    );
}

std::optional<ThumbFrame> ThumbGenerator::decode_frame_ffmpeg(
    const std::wstring& ffmpeg_path,
    const std::wstring& media_path,
    double sec,
    int64_t bucket_sec,
    IWICImagingFactory* wic_factory)
{
    if (stop_.load(std::memory_order_acquire) || !wic_factory) {
        return std::nullopt;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE raw_read = nullptr;
    HANDLE raw_write = nullptr;
    if (!CreatePipe(&raw_read, &raw_write, &sa, 0)) {
        return std::nullopt;
    }
    UniqueHandle stdout_read(raw_read);
    UniqueHandle stdout_write(raw_write);
    if (!SetHandleInformation(stdout_read.get(), HANDLE_FLAG_INHERIT, 0)) return std::nullopt;
    UniqueHandle dev_null(CreateFileW(
        L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
        &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (!dev_null) return std::nullopt;

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = stdout_write.get();
    si.hStdError = dev_null.get();
    si.hStdInput = dev_null.get();

    PROCESS_INFORMATION pi{};
    std::wstring cmd = build_ffmpeg_command(ffmpeg_path, media_path, sec);

    const BOOL ok = CreateProcessW(
        ffmpeg_path.c_str(),
        cmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW,
        nullptr,
        nullptr,
        &si,
        &pi
    );

    // Закрываем сторону записи в родительском процессе сразу после запуска
    stdout_write.reset();

    if (!ok) {
        return std::nullopt;
    }

    UniqueHandle proc(pi.hProcess);
    UniqueHandle thread(pi.hThread);

    std::vector<uint8_t> png_data;
    png_data.reserve(64 * 1024);
    uint8_t chunk[8192];

    const ULONGLONG start_tick = GetTickCount64();
    constexpr ULONGLONG kTimeoutMs = 4000;
    constexpr size_t kMaxPngBytes = 4 * 1024 * 1024;

    while (!stop_.load(std::memory_order_acquire) &&
           GetTickCount64() - start_tick < kTimeoutMs) {
        DWORD available = 0;
        if (PeekNamedPipe(stdout_read.get(), nullptr, 0, nullptr, &available, nullptr) && available) {
            DWORD read = 0;
            const DWORD count = std::min<DWORD>(available, sizeof(chunk));
            if (!ReadFile(stdout_read.get(), chunk, count, &read, nullptr) ||
                read == 0 || png_data.size() + read > kMaxPngBytes) break;
            png_data.insert(png_data.end(), chunk, chunk + read);
            continue;
        }

        const DWORD wait = WaitForSingleObject(proc.get(), 15);
        if (wait == WAIT_OBJECT_0) {
            // The producer may have filled the pipe between PeekNamedPipe and exit.
            available = 0;
            if (PeekNamedPipe(stdout_read.get(), nullptr, 0, nullptr, &available, nullptr) &&
                available) continue;
            DWORD exit_code = 0;
            if (!GetExitCodeProcess(proc.get(), &exit_code) || exit_code != 0) return std::nullopt;
            return decode_png_bytes_with_wic(
                png_data, bucket_sec, wic_factory);
        }
        if (wait != WAIT_TIMEOUT) break;
    }

    if (WaitForSingleObject(proc.get(), 0) == WAIT_TIMEOUT) {
        TerminateProcess(proc.get(), 1);
        WaitForSingleObject(proc.get(), 200);
    }
    return std::nullopt;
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
        auto frame = decode_frame_ffmpeg(ffmpeg_path, media_path, sec, bucket, wic_factory.Get());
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
