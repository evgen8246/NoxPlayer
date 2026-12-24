#include "ipc_bridge.hpp"
#include "win_util.hpp"

#include <cstdint>
#include <utility>

namespace {

bool read_exact(HANDLE handle, void* buffer, size_t size) {
    if (!handle || handle == INVALID_HANDLE_VALUE) return false;
    auto* ptr = static_cast<uint8_t*>(buffer);
    size_t total = 0;
    while (total < size) {
        DWORD chunk = 0;
        const DWORD to_read = static_cast<DWORD>(size - total);
        if (!ReadFile(handle, ptr + total, to_read, &chunk, nullptr) || chunk == 0) {
            return false;
        }
        total += chunk;
    }
    return true;
}

bool write_exact(HANDLE handle, const void* buffer, size_t size) {
    if (!handle || handle == INVALID_HANDLE_VALUE) return false;
    const auto* ptr = static_cast<const uint8_t*>(buffer);
    size_t total = 0;
    while (total < size) {
        DWORD chunk = 0;
        const DWORD to_write = static_cast<DWORD>(size - total);
        if (!WriteFile(handle, ptr + total, to_write, &chunk, nullptr) || chunk == 0) {
            return false;
        }
        total += chunk;
    }
    return true;
}

// Native Messaging and the pipe share one framing: u32 length, then UTF-8 JSON.
constexpr uint32_t kMaxMessageBytes = 1024 * 1024;

enum class FrameError { None, BadLength, Truncated };

FrameError read_message(HANDLE handle, std::string& json) {
    uint32_t len = 0;
    if (!read_exact(handle, &len, sizeof(len)) || len == 0 || len > kMaxMessageBytes) {
        return FrameError::BadLength;
    }
    json.assign(len, '\0');
    return read_exact(handle, json.data(), len) ? FrameError::None : FrameError::Truncated;
}

bool write_message(HANDLE handle, std::string_view json) {
    const uint32_t len = static_cast<uint32_t>(json.size());
    return write_exact(handle, &len, sizeof(len)) && write_exact(handle, json.data(), json.size());
}

constexpr ULONGLONG kClientTimeoutMs = 5000;

// Waits for a pending overlapped call, cancelling it on stop or timeout.
bool finish_io(HANDLE pipe, OVERLAPPED& io, HANDLE stop_event, DWORD timeout_ms, DWORD& transferred) {
    const HANDLE events[] = {stop_event, io.hEvent};
    if (WaitForMultipleObjects(2, events, FALSE, timeout_ms) != WAIT_OBJECT_0 + 1) {
        CancelIoEx(pipe, &io);
        // The kernel owns `io` until the cancellation completes.
        GetOverlappedResult(pipe, &io, &transferred, TRUE);
        return false;
    }
    return GetOverlappedResult(pipe, &io, &transferred, FALSE) != FALSE;
}

} // namespace

IpcBridge::~IpcBridge() {
    stop_server();
}

int IpcBridge::run_native_host_mode() {
    HANDLE h_in = GetStdHandle(STD_INPUT_HANDLE);
    HANDLE h_out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!h_in || h_in == INVALID_HANDLE_VALUE || !h_out || h_out == INVALID_HANDLE_VALUE) {
        return 1;
    }

    std::string payload;
    switch (read_message(h_in, payload)) {
        case FrameError::BadLength:
            write_message(h_out, R"({"ok":false,"error":"invalid_length"})");
            return 1;
        case FrameError::Truncated:
            write_message(h_out, R"({"ok":false,"error":"incomplete_read"})");
            return 1;
        case FrameError::None:
            break;
    }

    if (send_json_to_pipe(payload, true)) {
        write_message(h_out, R"({"ok":true})");
        return 0;
    }

    write_message(h_out, R"({"ok":false,"error":"pipe_connect_failed"})");
    return 1;
}

bool IpcBridge::send_json_to_pipe(const std::string& utf8_json, bool launch_if_missing) {
    auto try_open = []() -> HANDLE {
        return CreateFileW(kPipeName, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    };

    HANDLE pipe = try_open();
    if (pipe == INVALID_HANDLE_VALUE && launch_if_missing) {
        // Запускаем основной экземпляр NoxPlayer.exe и ждём поднятия пайпа до 3 сек
        const std::wstring exe = current_exe_path();
        if (!exe.empty()) {
            STARTUPINFOW si{sizeof(si)};
            PROCESS_INFORMATION pi{};
            if (CreateProcessW(exe.c_str(), nullptr, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
        }

        for (int attempt = 0; attempt < 30; ++attempt) {
            Sleep(100);
            if (WaitNamedPipeW(kPipeName, 100)) {
                pipe = try_open();
                if (pipe != INVALID_HANDLE_VALUE) break;
            }
        }
    }

    if (pipe == INVALID_HANDLE_VALUE) return false;

    const bool ok = write_message(pipe, utf8_json);
    FlushFileBuffers(pipe);
    CloseHandle(pipe);
    return ok;
}

void IpcBridge::start_server(HWND target_hwnd, UINT notify_msg) {
    stop_server();
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_event_) return;
    target_hwnd_ = target_hwnd;
    notify_msg_ = notify_msg;
    server_thread_ = std::thread([this]() { server_loop(); });
}

void IpcBridge::stop_server() {
    if (!server_thread_.joinable()) return;
    SetEvent(stop_event_);
    server_thread_.join();
    CloseHandle(stop_event_);
    stop_event_ = nullptr;
    target_hwnd_ = nullptr;
}

std::optional<MediaOpenRequest> IpcBridge::take_latest_request() {
    std::lock_guard lock(pending_mutex_);
    return std::exchange(pending_, std::nullopt);
}

void IpcBridge::accept_request(const std::string& json) {
    auto request = parse_media_request(json, utf8_to_utf16);
    if (!request) return;
    {
        std::lock_guard lock(pending_mutex_);
        pending_ = std::move(request);
    }
    if (target_hwnd_) PostMessageW(target_hwnd_, notify_msg_, 0, 0);
}

// A client that connects and stays silent is dropped after a deadline, and
// never delays shutdown.
void IpcBridge::serve_client(HANDLE pipe, HANDLE io_done) {
    const ULONGLONG deadline = GetTickCount64() + kClientTimeoutMs;
    const auto read_all = [&](void* data, uint32_t size) {
        auto* out = static_cast<uint8_t*>(data);
        while (size > 0) {
            const ULONGLONG now = GetTickCount64();
            OVERLAPPED io{};
            io.hEvent = io_done;
            if (now >= deadline ||
                (!ReadFile(pipe, out, size, nullptr, &io) && GetLastError() != ERROR_IO_PENDING)) {
                return false;
            }
            DWORD read = 0;
            if (!finish_io(pipe, io, stop_event_, static_cast<DWORD>(deadline - now), read) || !read) {
                return false;
            }
            out += read;
            size -= read;
        }
        return true;
    };

    uint32_t length = 0;
    if (!read_all(&length, sizeof(length)) || length == 0 || length > kMaxMessageBytes) return;
    std::string json(length, '\0');
    if (read_all(json.data(), length)) accept_request(json);
}

void IpcBridge::server_loop() {
    const HANDLE io_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!io_done) return;
    while (WaitForSingleObject(stop_event_, 0) == WAIT_TIMEOUT) {
        HANDLE pipe = CreateNamedPipeW(
            kPipeName,
            PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            1,
            0,
            64 * 1024,
            0,
            nullptr
        );
        if (pipe == INVALID_HANDLE_VALUE) {
            // Another player owns the pipe; take over after it closes.
            WaitForSingleObject(stop_event_, 200);
            continue;
        }

        OVERLAPPED io{};
        io.hEvent = io_done;
        bool connected = ConnectNamedPipe(pipe, &io) != FALSE;
        if (!connected) {
            const DWORD error = GetLastError();
            DWORD ignored = 0;
            connected = error == ERROR_PIPE_CONNECTED ||
                (error == ERROR_IO_PENDING && finish_io(pipe, io, stop_event_, INFINITE, ignored));
        }
        if (connected) serve_client(pipe, io_done);

        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
    CloseHandle(io_done);
}
