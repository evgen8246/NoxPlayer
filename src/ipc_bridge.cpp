#include "ipc_bridge.hpp"
#include "http_media_url.hpp"
#include "json_text.hpp"
#include "win_util.hpp"

#include <cstdint>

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

std::optional<MediaOpenRequest> IpcBridge::parse_request_json(const std::string& utf8_json) {
    const std::string url = json_text::string_field(utf8_json, "url");
    if (url.empty()) return std::nullopt;

    MediaOpenRequest req;
    req.url        = utf8_to_utf16(url);
    // The pipe must not make the player open local files or other protocols.
    if (!media::has_http_scheme(req.url)) return std::nullopt;
    req.title      = utf8_to_utf16(json_text::string_field(utf8_json, "title"));
    req.referer    = utf8_to_utf16(json_text::string_field(utf8_json, "referer"));
    req.origin     = utf8_to_utf16(json_text::string_field(utf8_json, "origin"));
    req.user_agent = utf8_to_utf16(json_text::string_field(utf8_json, "user_agent"));
    req.cookie     = utf8_to_utf16(json_text::string_field(utf8_json, "cookie"));
    return req;
}

void IpcBridge::start_server(HWND target_hwnd, UINT notify_msg) {
    stop_server();
    target_hwnd_ = target_hwnd;
    notify_msg_ = notify_msg;
    stop_.store(false, std::memory_order_release);
    server_thread_ = std::thread([this]() { server_loop(); });
}

void IpcBridge::stop_server() {
    if (!server_thread_.joinable()) return;
    stop_.store(true, std::memory_order_release);
    // Разблокируем ConnectNamedPipe фиктивным подключением
    HANDLE wake = CreateFileW(kPipeName, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (wake != INVALID_HANDLE_VALUE) {
        CloseHandle(wake);
    }
    server_thread_.join();
    target_hwnd_ = nullptr;
}

std::optional<MediaOpenRequest> IpcBridge::pop_pending_request() {
    std::lock_guard lock(queue_mtx_);
    if (pending_.empty()) return std::nullopt;
    MediaOpenRequest req = std::move(pending_.front());
    pending_.pop();
    return req;
}

void IpcBridge::receive_request(HANDLE pipe) {
    std::string json;
    if (read_message(pipe, json) != FrameError::None) return;
    auto request = parse_request_json(json);
    if (!request) return;
    {
        std::lock_guard lock(queue_mtx_);
        pending_.push(std::move(*request));
    }
    if (target_hwnd_) PostMessageW(target_hwnd_, notify_msg_, 0, 0);
}

void IpcBridge::server_loop() {
    while (!stop_.load(std::memory_order_acquire)) {
        HANDLE pipe = CreateNamedPipeW(
            kPipeName,
            PIPE_ACCESS_INBOUND,
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            1,
            0,
            64 * 1024,
            0,
            nullptr
        );
        if (pipe == INVALID_HANDLE_VALUE) {
            Sleep(200);
            continue;
        }

        // A fast close may precede pipe creation, so the wake-up can miss it.
        if (stop_.load(std::memory_order_acquire)) {
            CloseHandle(pipe);
            break;
        }
        const BOOL connected = ConnectNamedPipe(pipe, nullptr) || (GetLastError() == ERROR_PIPE_CONNECTED);
        if (connected && !stop_.load(std::memory_order_acquire)) receive_request(pipe);

        DisconnectNamedPipe(pipe);
        CloseHandle(pipe);
    }
}
