#pragma once

#include <chrono>
#include <optional>

enum class ScrubPhase { Begin, Drag, Commit };

class ScrubThrottle {
public:
    using Clock = std::chrono::steady_clock;

    bool should_seek(ScrubPhase phase, Clock::time_point now = Clock::now()) {
        if (phase == ScrubPhase::Commit) {
            last_seek_.reset();
            return true;
        }

        if (phase == ScrubPhase::Drag && last_seek_ &&
            now - *last_seek_ < std::chrono::milliseconds(50)) {
            return false;
        }
        last_seek_ = now;
        return true;
    }

private:
    std::optional<Clock::time_point> last_seek_;
};
