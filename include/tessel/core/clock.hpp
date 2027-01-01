#pragma once

#include "tessel/core/types.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace tessel {

class Clock {
public:
    using SteadyClock = std::chrono::steady_clock;

    static constexpr f64 kDefaultFixedDt = 1.0 / 60.0;
    static constexpr f64 kDefaultMaxFrameDt = 0.25;

    explicit Clock(f64 fixed_dt = kDefaultFixedDt, f64 max_frame_dt = kDefaultMaxFrameDt);

    void reset();
    f32 tick();

    bool consume_fixed_step();
    f32 fixed_dt() const { return static_cast<f32>(fixed_dt_); }
    f32 delta_time() const { return static_cast<f32>(frame_dt_); }
    f64 total_time() const { return total_time_; }
    f64 time_scale() const { return time_scale_; }
    void set_time_scale(f64 scale) {
        if (!std::isfinite(scale)) {
            return;
        }
        time_scale_ = std::max(0.0, scale);
    }
    f32 fps() const { return fps_; }

private:
    SteadyClock::time_point last_time_;
    f64 fixed_dt_;
    f64 max_frame_dt_;
    f64 frame_dt_ = 0.0;
    f64 accumulator_ = 0.0;
    f64 total_time_ = 0.0;
    f64 time_scale_ = 1.0;
    f32 fps_ = 60.0f;
};

} // namespace tessel
