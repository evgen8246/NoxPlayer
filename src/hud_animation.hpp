#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <optional>

// All HUD transitions advance on the same presented-frame clock.
class HudAnimation {
public:
    using Clock = std::chrono::steady_clock;

    struct Targets {
        bool popup;
        bool scrub;
        bool playlist;
    };

    bool start() {
        if (running_) return false;
        previous_.reset();
        running_ = true;
        return true;
    }

    void advance(Clock::time_point now, Targets targets) {
        if (!running_) return;
        using Milliseconds = std::chrono::duration<float, std::milli>;
        // Bound late frames so a stalled presentation cannot skip an animation.
        const float elapsed = previous_ ? std::clamp(Milliseconds(now - *previous_).count(), 0.f, 34.f) : 8.f;
        previous_ = now;
        running_ = false;
        const auto step = [&](float& value, bool open, float duration_ms) {
            const float target = open ? 1.f : 0.f;
            const float delta = elapsed / duration_ms;
            value += std::clamp(target - value, -delta, delta);
            if (std::abs(value - target) <= 0.001f) value = target;
            else running_ = true;
        };
        step(popup_, targets.popup, 80.f);
        step(scrub_, targets.scrub, 64.f);
        step(playlist_, targets.playlist, 240.f);
    }

    bool running() const { return running_; }
    float popup() const { return popup_; }
    float scrub() const { return scrub_; }
    float playlist() const { return playlist_; }
    void reset_popup() { popup_ = 0.f; }

private:
    bool running_ = false;
    std::optional<Clock::time_point> previous_;
    float popup_ = 0.f;
    float scrub_ = 0.f;
    float playlist_ = 0.f;
};
