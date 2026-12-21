#pragma once

#include <chrono>
#include <cstdint>
#include <future>

// The first call is at entry to wWinMain. External launch tests also include
// the OS loader and time spent before the application entry point.
inline int64_t startup_ms() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return duration_cast<milliseconds>(steady_clock::now() - start).count();
}

// Let a normal first paint finish before the DLL loader and driver compete
// for the Windows loader lock. If the desktop stalls in ShowWindow, start the
// workers anyway. Only workers wait, and both share the same deadline.
struct FirstPaint {
    std::shared_future<void> shown;
    std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + std::chrono::milliseconds(50);

    void wait() const { shown.wait_until(deadline); }
};

struct StartupTimings {
    int64_t entry = 0;
    int64_t settings = 0;
    int64_t registration = 0;
    int64_t owner = 0;
    int64_t frame = 0;
    int64_t overlay = 0;
    int64_t workers = 0;
    int64_t shown = 0;
    int64_t window = -1;
    int64_t hud = -1;
};
