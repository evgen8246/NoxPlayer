#ifdef NDEBUG
#undef NDEBUG
#endif

#include "scrub_throttle.hpp"

#include <cassert>
#include <chrono>

using namespace std::chrono_literals;

int main() {
    ScrubThrottle throttle;
    const auto now = ScrubThrottle::Clock::time_point{};

    assert(throttle.should_seek(ScrubPhase::Begin, now));
    assert(!throttle.should_seek(ScrubPhase::Drag, now + 1ms));
    assert(!throttle.should_seek(ScrubPhase::Drag, now + 49ms));
    assert(throttle.should_seek(ScrubPhase::Drag, now + 50ms));
    assert(!throttle.should_seek(ScrubPhase::Drag, now + 51ms));
    assert(throttle.should_seek(ScrubPhase::Commit, now + 52ms));

    assert(throttle.should_seek(ScrubPhase::Begin, now + 53ms));
    assert(throttle.should_seek(ScrubPhase::Begin, now + 54ms));
    assert(!throttle.should_seek(ScrubPhase::Drag, now + 55ms));
    assert(throttle.should_seek(ScrubPhase::Commit, now + 56ms));
}
