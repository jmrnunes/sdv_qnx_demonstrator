/* The vehicle's speed, smoothed, for cruise control and emergency braking (C++17, no operating system calls, no heap). On the stand and on the ground the speed
 * the vehicle reports jumps at a steady throttle (on 2026-12-11, at 22 % of throttle: 26.8, 27.4, 60.6, 22.0 km/h a second apart); a function that acts on
 * each reading then reacts to jumps that are not there. A first-order low pass with the time constant speed.filter_s (config/vehicle_calibration.json).
 * It starts from the first reading after a loss, not from 0. The stability control keeps the readings as they come: it judges a locked or spinning wheel by them. */
#ifndef SDV_CORE_SPEED_FILTER_HPP
#define SDV_CORE_SPEED_FILTER_HPP
#include <algorithm>
#include <cstdint>

#include "calibration_values.hpp"

namespace sdv::core {

class SpeedFilter {
public:
    /* The smoothed speed at `nowMs` (the host's monotonic clock) from the newest reading. `valid` false (the reading is not current): the reading is given back
     * as it is, as the caller had it before, and the filter starts again from the next current one. */
    float step(bool valid, float speedMps, std::uint64_t nowMs) noexcept
    {
        if (!valid) {
            have_ = false;
            return speedMps;
        }
        if (!have_ || (nowMs < lastMs_)) {
            have_ = true;
            valueMps_ = speedMps;
        } else {
            const float dtS = std::min(static_cast<float>(nowMs - lastMs_) / 1000.0F, 0.2F);
            const float tauS = sdv::calibration::kSpeedFilterS;
            valueMps_ += ((tauS + dtS) > 0.0F) ? ((dtS / (tauS + dtS)) * (speedMps - valueMps_)) : (speedMps - valueMps_);
        }
        lastMs_ = nowMs;
        return valueMps_;
    }

private:
    bool have_ = false;
    float valueMps_ = 0.0F;
    std::uint64_t lastMs_ = 0U;
};

}  // namespace sdv::core
#endif
