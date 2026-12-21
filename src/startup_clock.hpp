#pragma once

#include <chrono>
#include <cstdint>

// The first call is at entry to wWinMain. External launch tests also include
// the OS loader and time spent before the application entry point.
inline int64_t startup_ms() {
    using namespace std::chrono;
    static const auto start = steady_clock::now();
    return duration_cast<milliseconds>(steady_clock::now() - start).count();
}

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
