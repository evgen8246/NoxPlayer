#include "thumb_decoder.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <format>

using Microsoft::WRL::ComPtr;

namespace {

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

std::optional<ThumbFrame> decode_png_bytes_with_wic(
    const std::vector<uint8_t>& png_bytes,
    int64_t bucket_sec,
    IWICImagingFactory* wic_factory) {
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

std::wstring build_ffmpeg_command(const std::wstring& ffmpeg_path,
                                  const std::wstring& media_path, double sec) {
    return std::format(
        L"{} -nostdin -v error -ss {:.2f} -i {} -frames:v 1 "
        L"-vf \"scale=240:-2:flags=lanczos\" -f image2pipe -vcodec png -",
        quote_win_arg(ffmpeg_path),
        std::max(0.0, sec),
        quote_win_arg(media_path)
    );
}

} // namespace

std::optional<ThumbFrame> decode_thumbnail(
    const std::wstring& ffmpeg_path,
    const std::wstring& media_path,
    double sec,
    int64_t bucket_sec,
    IWICImagingFactory* wic_factory,
    const std::atomic_bool& stop) {
    if (stop.load(std::memory_order_acquire) || !wic_factory) {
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

    while (!stop.load(std::memory_order_acquire) &&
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
