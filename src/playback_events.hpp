#pragma once

#include <algorithm>
#include <cstdint>
#include <cmath>
#include <optional>

inline bool completed_position(double position, double duration) {
    return std::isfinite(position) && std::isfinite(duration) &&
        position > 0.0 && duration > 0.0 && position >= duration - 0.5;
}

// mpv can repeat EOF while keep-open is active. Notify once, after draining
// the event batch. A seek or media change cancels an unconsumed notification.
class EndOfFile {
public:
    void observe(bool reached, bool loaded) {
        if (!reached || !loaded) phase_ = Phase::Playing;
        else if (phase_ == Phase::Playing) phase_ = Phase::Pending;
    }

    bool take_pending() {
        if (phase_ != Phase::Pending) return false;
        phase_ = Phase::Delivered;
        return true;
    }

private:
    enum class Phase { Playing, Pending, Delivered };
    Phase phase_ = Phase::Playing;
};

class BufferingNotice {
public:
    std::optional<int64_t> update(bool buffering, int64_t percent) {
        if (!buffering) {
            last_.reset();
            return {};
        }
        percent = std::clamp<int64_t>(percent, 0, 100);
        if (last_ == percent) return {};
        last_ = percent;
        return percent;
    }

private:
    std::optional<int64_t> last_;
};
