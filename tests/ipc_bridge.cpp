#ifdef NDEBUG
#undef NDEBUG
#endif

#include "ipc_bridge.hpp"

#include <cassert>
#include <cstdint>
#include <cstdlib>
#include <thread>
#include <string>

namespace {
const std::wstring test_pipe = std::wstring(IpcBridge::kPipeName) + L"-test-" + std::to_wstring(GetCurrentProcessId());

HANDLE connect(DWORD access = GENERIC_WRITE) {
    for (int i = 0; i < 1000; ++i) {
        const HANDLE pipe = CreateFileW(test_pipe.c_str(), access, 0, nullptr, OPEN_EXISTING, 0, nullptr);
        if (pipe != INVALID_HANDLE_VALUE) return pipe;
        Sleep(10);
    }
    std::abort();
}

void send(const std::string& json) {
    const HANDLE pipe = connect();
    const auto length = static_cast<uint32_t>(json.size());
    DWORD written = 0;
    assert(WriteFile(pipe, &length, sizeof(length), &written, nullptr));
    assert(WriteFile(pipe, json.data(), length, &written, nullptr));
    FlushFileBuffers(pipe);
    CloseHandle(pipe);
}

std::string send_confirmed() {
    const HANDLE pipe = connect(GENERIC_READ | GENERIC_WRITE);
    const std::string json = R"({"url":"https://example.com/slow.m3u8","confirm":"playback"})";
    const auto length = static_cast<uint32_t>(json.size());
    DWORD count = 0;
    assert(WriteFile(pipe, &length, sizeof(length), &count, nullptr));
    assert(WriteFile(pipe, json.data(), length, &count, nullptr));
    uint32_t size = 0;
    assert(ReadFile(pipe, &size, sizeof(size), &count, nullptr) && count == sizeof(size));
    std::string response(size, '\0');
    assert(ReadFile(pipe, response.data(), size, &count, nullptr) && count == size);
    const uint8_t received = 1;
    assert(WriteFile(pipe, &received, sizeof(received), &count, nullptr));
    CloseHandle(pipe);
    return response;
}

std::optional<MediaOpenRequest> wait_request(IpcBridge& bridge) {
    for (int i = 0; i < 1000; ++i) {
        if (auto request = bridge.take_latest_request()) return request;
        Sleep(10);
    }
    return std::nullopt;
}
}

int main() {
    IpcBridge bridge(test_pipe);
    bridge.start_server(nullptr, 0);

    send(R"({"url":"file:///c:/secret.txt"})");  // Rejected.
    send(R"({"url":"https://example.com/a.m3u8","title":"T"})");
    auto request = wait_request(bridge);
    assert(request && request->url == L"https://example.com/a.m3u8" && request->title == L"T");

    // A silent client is dropped and the next one is served.
    const HANDLE silent = connect();
    send(R"({"url":"http://example.com/b"})");
    request = wait_request(bridge);
    assert(request && request->url == L"http://example.com/b");
    CloseHandle(silent);

    // ... and one that is still connected does not delay shutdown.
    const HANDLE held = connect();
    Sleep(100);
    const ULONGLONG start = GetTickCount64();
    bridge.stop_server();
    assert(GetTickCount64() - start < 1000);
    CloseHandle(held);

    bridge.start_server(nullptr, 0);  // Restart, then stop while idle.
    Sleep(100);
    bridge.stop_server();

    IpcBridge timed(test_pipe, 250);
    timed.start_server(nullptr, 0);
    std::string response;
    std::thread slow([&] { response = send_confirmed(); });
    request = wait_request(timed);
    assert(request && request->confirmation_id);
    const auto expired = request->confirmation_id;
    slow.join();
    assert(response.find("playback_timeout") != std::string::npos);
    const auto cancelled = timed.take_cancelled_requests();
    assert(cancelled.size() == 1 && cancelled.front() == expired);
    timed.complete_request(expired, true);

    std::thread fast([&] { response = send_confirmed(); });
    request = wait_request(timed);
    assert(request && request->confirmation_id != expired);
    timed.complete_request(request->confirmation_id, true);
    fast.join();
    assert(response.find("playing") != std::string::npos);
    assert(timed.take_cancelled_requests().empty());
    timed.stop_server();
}
