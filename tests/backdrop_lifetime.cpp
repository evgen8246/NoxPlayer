#include "backdrop_capture.hpp"

#include <d3d11.h>
#include <roapi.h>
#include <cstdio>

namespace {
void pump(DWORD milliseconds) {
    const ULONGLONG until = GetTickCount64() + milliseconds;
    do {
        MSG message{};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        Sleep(10);
    } while (GetTickCount64() < until);
}
}

int run_capture_test() {
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
            &device, nullptr, nullptr))) {
        return 77;
    }
    HWND window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"STATIC", L"Capture test",
        WS_POPUP | WS_VISIBLE, 30, 30, 160, 100, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    if (!window) return 77;
    BackdropCapture capture;
    int frames = 0;
    auto cycle = [&] {
        if (!capture.start(window, window, device.Get())) return false;
        pump(100);
        if (capture.update()) ++frames;
        capture.stop();
        pump(40);
        return true;
    };
    for (int i = 0; i < 3; ++i) {
        if (!cycle()) {
            DestroyWindow(window);
            return 77;
        }
    }
    if (!frames) {
        DestroyWindow(window);
        return 77;
    }
    DWORD before = 0, after = 0;
    const DWORD gdi_before = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    const bool measured = GetProcessHandleCount(GetCurrentProcess(), &before) != FALSE;
    bool ok = measured;
    for (int i = 0; i < 16; ++i) if (!cycle()) { ok = false; break; }
    pump(500);
    ok = GetProcessHandleCount(GetCurrentProcess(), &after) && ok;
    const DWORD gdi_after = GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS);
    std::printf("Handles %lu -> %lu, GDI %lu -> %lu\n", before, after, gdi_before, gdi_after);
    // Windows may retain a few shared graphics worker resources after capture stops.
    ok = ok && after <= before + 12 && gdi_after <= gdi_before + 2;
    capture.stop();
    DestroyWindow(window);
    device.Reset();
    return ok ? 0 : 1;
}

int main() {
    if (FAILED(RoInitialize(RO_INIT_SINGLETHREADED))) return 77;
    const int result = run_capture_test();
    RoUninitialize();
    return result;
}
