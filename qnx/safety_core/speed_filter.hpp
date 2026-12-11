/* The vehicle's speed, checked and smoothed, for cruise control and emergency braking (C++17, no operating system calls, no heap). On the stand and on the
 * ground the speed the vehicle reports jumps at a steady throttle (on 2026-12-11, at 22 % of throttle: 26.8, 27.4, 60.6, 22.0 km/h a second apart), and the
 * author heard cruise control go to full throttle before it ended: a single reading of 0 at 25 km/h makes it add throttle that it takes back only slowly.
 * Two steps (docs/architecture/cruise_control.md section 7):
 *  - a reading further from the last one taken than speed.max_change_mps2 x the time between them, on the vehicle's own clock, is ignored and the last one
 *    taken stands. The allowed change grows with the time, so a speed that stays (a real stop) is taken as fast as the vehicle can reach it;
 *  - a first-order low pass with the time constant speed.filter_s.
 * It starts from the first reading after a loss, not from 0. The stability control keeps the readings as they come: it judges a locked or spinning wheel by them. */
#ifndef SDV_CORE_SPEED_FILTER_HPP
#define SDV_CORE_SPEED_FILTER_HPP
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "calibration_values.hpp"

namespace sdv::core {

class SpeedFilter {
public:
    /* The smoothed speed at `nowMs` (the host's monotonic clock) from the newest reading, sent at `readingMs` (the vehicle's clock: the same value for the
     * same frame). `valid` false (the reading is not current): the reading is given back as it is, as the caller had it before, and the filter starts again
     * from the next current one. */
    float step(bool valid, float speedMps, std::uint32_t readingMs, std::uint64_t nowMs) noexcept
    {
        if (!valid) {
            have_ = false;
            return speedMps;
        }
        if (!have_ || (nowMs < lastMs_)) {
            have_ = true;
            valueMps_ = speedMps;
            takenMps_ = speedMps;
            takenAtMs_ = readingMs;
            ignoredAtMs_ = readingMs;
        } else {
            const std::uint32_t sinceMs = readingMs - takenAtMs_;   // wraps with the vehicle's clock; a sender that starts again gives a large one
            const float allowedMps = sdv::calibration::kSpeedMaxChangeMps2 * (static_cast<float>(sinceMs) / 1000.0F);
            if (std::fabs(speedMps - takenMps_) <= allowedMps) {
                takenMps_ = speedMps;
                takenAtMs_ = readingMs;
            } else if (readingMs != ignoredAtMs_) {   // the core sees each frame several times; count it once
                ignoredAtMs_ = readingMs;
                ++ignored_;
            } else {
                // the frame already counted
            }
            const float dtS = std::min(static_cast<float>(nowMs - lastMs_) / 1000.0F, 0.2F);
            const float tauS = sdv::calibration::kSpeedFilterS;
            valueMps_ += ((tauS + dtS) > 0.0F) ? ((dtS / (tauS + dtS)) * (takenMps_ - valueMps_)) : (takenMps_ - valueMps_);
        }
        lastMs_ = nowMs;
        return valueMps_;
    }

    /* Readings ignored since the start, one per frame; wraps. */
    std::uint16_t ignored() const noexcept { return ignored_; }

private:
    bool have_ = false;
    float valueMps_ = 0.0F;
    std::uint64_t lastMs_ = 0U;
    float takenMps_ = 0.0F;          // the last reading taken
    std::uint32_t takenAtMs_ = 0U;   // its time on the vehicle's clock
    std::uint32_t ignoredAtMs_ = 0U; // the last frame ignored, so that it is counted once
    std::uint16_t ignored_ = 0U;
};

}  // namespace sdv::core
#endif
