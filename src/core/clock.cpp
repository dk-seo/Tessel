#include "tessel/core/clock.hpp"

#include <algorithm>
#include <cmath>

namespace tessel {

Clock::Clock(f64 fixed_dt, f64 max_frame_dt)
    : last_time_(SteadyClock::now())
    , fixed_dt_((std::isfinite(fixed_dt) && fixed_dt > 0.0) ? fixed_dt : kDefaultFixedDt)
    , max_frame_dt_((std::isfinite(max_frame_dt) && max_frame_dt >= 0.0) ? max_frame_dt : kDefaultMaxFrameDt) {}

void Clock::reset() {
    last_time_ = SteadyClock::now();
    frame_dt_ = 0.0;
    accumulator_ = 0.0;
    total_time_ = 0.0;
}

f32 Clock::tick() {
    const auto now = SteadyClock::now();
    f64 raw_dt = std::chrono::duration<f64>(now - last_time_).count();
    last_time_ = now;

    if (raw_dt < 0.0) {
        raw_dt = 0.0;
    }
    const f64 clamped_dt = std::min(raw_dt, max_frame_dt_);
    frame_dt_ = clamped_dt * time_scale_;
    total_time_ += frame_dt_;
    accumulator_ += frame_dt_;

    if (raw_dt > 1e-6) {
        const f32 inst_fps = static_cast<f32>(1.0 / raw_dt);
        fps_ = fps_ * 0.9f + inst_fps * 0.1f;
    }

    return static_cast<f32>(frame_dt_);
}

bool Clock::consume_fixed_step() {
    if (!std::isfinite(accumulator_) || !(fixed_dt_ > 0.0)) {
        return false;
    }
    if (accumulator_ >= fixed_dt_) {
        accumulator_ -= fixed_dt_;
        return true;
    }
    return false;
}

} // namespace tessel
