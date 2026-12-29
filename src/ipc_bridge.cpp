#include "ipc_bridge.hpp"
#include "json_text.hpp"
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
constexpr DWORD kPlaybackTimeoutMs = 12000;

bool wants_confirmation(std::string_view json) {
    return json_text::string_field(json, "confirm") == "playback";
}

// Waits for a pending overlapped call, cancelling it on stop or timeout.
bool finish_io(HANDLE pipe, OVERLAPPED& io, HANDLE stop_event, DWORD timeout_ms, DWORD& transferred) {
    const HANDLE events[] = {stop_event, io.hEvent};
    const bool completed = stop_event
        ? WaitForMultipleObjects(2, events, FALSE, timeout_ms) == WAIT_OBJECT_0 + 1
        : WaitForSingleObject(io.hEvent, timeout_ms) == WAIT_OBJECT_0;
    if (!completed) {
        CancelIoEx(pipe, &io);
        // The kernel owns `io` until the cancellation completes.
        GetOverlappedResult(pipe, &io, &transferred, TRUE);
        return false;
    }
    return GetOverlappedResult(pipe, &io, &transferred, FALSE) != FALSE;
}

bool transfer(HANDLE pipe, HANDLE io_done, HANDLE stop_event, void* data,
              DWORD size, ULONGLONG deadline, bool writing) {
    auto* bytes = static_cast<uint8_t*>(data);
    while (size > 0) {
        const ULONGLONG now = GetTickCount64();
        if (now >= deadline) return false;
        OVERLAPPED io{};
        io.hEvent = io_done;
        ResetEvent(io_done);
        const BOOL started = writing ? WriteFile(pipe, bytes, size, nullptr, &io)
                                     : ReadFile(pipe, bytes, size, nullptr, &io);
        if (!started && GetLastError() != ERROR_IO_PENDING) return false;
        DWORD count = 0;
        if (!finish_io(pipe, io, stop_event, static_cast<DWORD>(deadline - now), count) || !count) {
            return false;
        }
        size -= count;
        bytes += count;
    }
    return true;
}

bool write_pipe_frame(HANDLE pipe, HANDLE io, HANDLE stop, std::string payload, ULONGLONG deadline) {
    DWORD size = static_cast<DWORD>(payload.size());
    return transfer(pipe, io, stop, &size, sizeof(size), deadline, true) &&
           transfer(pipe, io, stop, payload.data(), size, deadline, true);
}

bool read_pipe_frame(HANDLE pipe, HANDLE io, HANDLE stop, std::string& payload, ULONGLONG deadline) {
    DWORD size = 0;
    if (!transfer(pipe, io, stop, &size, sizeof(size), deadline, false) ||
        size == 0 || size > kMaxMessageBytes) return false;
    payload.assign(size, '\0');
    return transfer(pipe, io, stop, payload.data(), size, deadline, false);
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

    return write_message(h_out, send_json_to_pipe(payload)) ? 0 : 1;
}

std::string IpcBridge::send_json_to_pipe(const std::string& utf8_json) {
    const bool confirm = wants_confirmation(utf8_json);
    const auto try_open = [confirm]() {
        const DWORD access = confirm ? GENERIC_READ | GENERIC_WRITE : GENERIC_WRITE;
        return CreateFileW(kPipeName, access, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
    };

    HANDLE pipe = try_open();
    if (pipe == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND) {
            const std::wstring exe = current_exe_path();
            STARTUPINFOW si{sizeof(si)};
            PROCESS_INFORMATION pi{};
            if (!exe.empty() && CreateProcessW(exe.c_str(), nullptr, nullptr, nullptr, FALSE, 0,
                                              nullptr, nullptr, &si, &pi)) {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
        }
        const ULONGLONG deadline = GetTickCount64() + 3000;
        while (GetTickCount64() < deadline) {
            Sleep(50);
            pipe = try_open();
            if (pipe != INVALID_HANDLE_VALUE) break;
        }
    }
    if (pipe == INVALID_HANDLE_VALUE) return R"({"ok":false,"error":"pipe_connect_failed"})";

    std::string response = R"({"ok":false,"error":"pipe_transfer_failed"})";
    const HANDLE io = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (io) {
        if (write_pipe_frame(pipe, io, nullptr, utf8_json, GetTickCount64() + kClientTimeoutMs)) {
            if (!confirm) {
                response = R"({"ok":true})";
            } else {
                const ULONGLONG deadline = GetTickCount64() + kPlaybackTimeoutMs + kClientTimeoutMs;
                if (read_pipe_frame(pipe, io, nullptr, response, deadline)) {
                    uint8_t received = 1;
                    transfer(pipe, io, nullptr, &received, sizeof(received), deadline, true);
                } else {
                    response = R"({"ok":false,"error":"confirmation_unavailable"})";
                }
            }
        }
        CloseHandle(io);
    }
    CloseHandle(pipe);
    return response;
}


void IpcBridge::start_server(HWND target_hwnd, UINT notify_msg) {
    stop_server();
    stop_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    confirmation_event_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stop_event_ || !confirmation_event_) {
        if (stop_event_) CloseHandle(std::exchange(stop_event_, nullptr));
        if (confirmation_event_) CloseHandle(std::exchange(confirmation_event_, nullptr));
        return;
    }
    target_hwnd_ = target_hwnd;
    notify_msg_ = notify_msg;
    server_thread_ = std::thread([this]() { server_loop(); });
}

void IpcBridge::request_stop() {
    if (stop_event_) SetEvent(stop_event_);
}

void IpcBridge::stop_server() {
    if (!server_thread_.joinable()) return;
    request_stop();
    server_thread_.join();
    CloseHandle(stop_event_);
    stop_event_ = nullptr;
    CloseHandle(std::exchange(confirmation_event_, nullptr));
    target_hwnd_ = nullptr;
}

std::optional<MediaOpenRequest> IpcBridge::take_latest_request() {
    std::lock_guard lock(pending_mutex_);
    return std::exchange(pending_, std::nullopt);
}

std::vector<uint64_t> IpcBridge::take_cancelled_requests() {
    std::lock_guard lock(pending_mutex_);
    return std::exchange(cancelled_, {});
}

void IpcBridge::complete_request(uint64_t id, bool playing) {
    std::lock_guard lock(pending_mutex_);
    if (id == 0 || id != waiting_id_) return;
    playing_ = playing;
    waiting_id_ = 0;
    SetEvent(confirmation_event_);
}

void IpcBridge::serve_client(HANDLE pipe, HANDLE io_done) {
    std::string json;
    if (!read_pipe_frame(pipe, io_done, stop_event_, json, GetTickCount64() + kClientTimeoutMs)) return;
    auto request = parse_media_request(json, utf8_to_utf16);
    const bool confirm = wants_confirmation(json);
    std::string response = R"({"ok":false,"error":"invalid_stream"})";
    if (request) {
        uint64_t id = 0;
        {
            std::lock_guard lock(pending_mutex_);
            if (confirm) {
                ResetEvent(confirmation_event_);
                playing_ = false;
                waiting_id_ = id = ++next_confirmation_id_;
                request->confirmation_id = id;
            }
            pending_ = std::move(request);
        }
        if (target_hwnd_) PostMessageW(target_hwnd_, notify_msg_, 0, 0);
        if (!confirm) return;

        const HANDLE events[] = {stop_event_, confirmation_event_};
        const DWORD result = WaitForMultipleObjects(2, events, FALSE, playback_timeout_ms_);
        bool cancelled = false;
        {
            std::lock_guard lock(pending_mutex_);
            if (result == WAIT_OBJECT_0) return;
            // Completion and timeout may arrive together. Resolve under the same lock.
            if (waiting_id_ == id) {
                waiting_id_ = 0;
                if (pending_ && pending_->confirmation_id == id) pending_.reset();
                cancelled_.push_back(id);
                cancelled = true;
                response = R"({"ok":false,"error":"playback_timeout"})";
            } else if (playing_) {
                response = R"({"ok":true,"status":"playing"})";
            } else {
                response = R"({"ok":false,"error":"playback_failed"})";
            }
        }
        if (cancelled && target_hwnd_) PostMessageW(target_hwnd_, notify_msg_, 0, 0);
    }
    if (!confirm) return;
    const ULONGLONG deadline = GetTickCount64() + kClientTimeoutMs;
    if (write_pipe_frame(pipe, io_done, stop_event_, std::move(response), deadline)) {
        // Let the client consume the reply before disconnecting the pipe.
        uint8_t received = 0;
        transfer(pipe, io_done, stop_event_, &received, sizeof(received), deadline, false);
    }
}


void IpcBridge::server_loop() {
    const HANDLE io_done = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!io_done) return;
    while (WaitForSingleObject(stop_event_, 0) == WAIT_TIMEOUT) {
        HANDLE pipe = CreateNamedPipeW(
            server_pipe_.c_str(),
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            1,
            4096,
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
        ResetEvent(io_done);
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
