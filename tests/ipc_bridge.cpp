#ifdef NDEBUG
#undef NDEBUG
#endif

#include "ipc_bridge.hpp"

#include <cassert>
#include <cstdint>
#include <cstdlib>

namespace {
const std::wstring test_pipe = std::wstring(IpcBridge::kPipeName) + L"-test-" + std::to_wstring(GetCurrentProcessId());

HANDLE connect() {
    for (int i = 0; i < 1000; ++i) {
        const HANDLE pipe = CreateFileW(test_pipe.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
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
}
