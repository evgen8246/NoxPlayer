#ifdef NDEBUG
#undef NDEBUG
#endif

#include "single_instance.hpp"

#include <cassert>
#include <thread>

namespace {
constexpr wchar_t kClass[] = L"NoxSingleInstanceTest";
std::vector<std::wstring> received;

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wp, LPARAM lp) {
    if (message == WM_COPYDATA) {
        const auto inputs = SingleInstance::read(*reinterpret_cast<const COPYDATASTRUCT*>(lp));
        if (inputs) received = *inputs;
        return inputs ? TRUE : FALSE;
    }
    return DefWindowProcW(window, message, wp, lp);
}

// Runs forward() on another thread while this one serves the window.
bool forward_from_second(const std::filesystem::path& config) {
    bool accepted = false;
    std::thread second([&] {
        SingleInstance instance(config);
        accepted = instance.forward(kClass, {L"https://example.com/a", L"clip.mkv"});
        PostThreadMessageW(GetWindowThreadProcessId(FindWindowW(kClass, nullptr), nullptr), WM_APP, 0, 0);
    });
    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0 && message.message != WM_APP) {
        DispatchMessageW(&message);
    }
    second.join();
    return accepted;
}
}

int main() {
    WNDCLASSW type{};
    type.lpfnWndProc = window_proc;
    type.lpszClassName = kClass;
    RegisterClassW(&type);
    const HWND window = CreateWindowW(kClass, L"", WS_OVERLAPPED, 0, 0, 1, 1, nullptr, nullptr, nullptr, nullptr);
    assert(window);

    const std::filesystem::path config = L"C:\\nox-test\\config";
    SingleInstance first(config);
    assert(!first.forward(kClass, {L"a"}));  // Nobody else is running.
    first.publish(window);

    assert(forward_from_second(config));
    assert(received.size() == 2 && received[0] == L"https://example.com/a");
    assert(std::filesystem::path(received[1]).is_absolute());

    // Another settings folder is another player.
    SingleInstance other(L"C:\\nox-test\\other");
    assert(!other.forward(kClass, {L"a"}));

    // After the first one closes, a new launch must not wait for it.
    first.retract(window);
    const ULONGLONG start = GetTickCount64();
    SingleInstance later(config);
    assert(!later.forward(kClass, {L"a"}));
    assert(GetTickCount64() - start < 1000);
    DestroyWindow(window);
}
