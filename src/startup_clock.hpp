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
