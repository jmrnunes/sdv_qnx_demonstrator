/* The vehicle's speed, averaged over two turns of the speed sensor's shaft, for cruise control, emergency braking and the cluster's speedometer (C++17, no
 * operating system calls, no heap).
 *
 * Why: the truck's speed ripples by about +-1.5 km/h (full-size) at a steady throttle, with the turns of the sensor's shaft (its 3D-printed gears): on the stand
 * on 2026-12-11 it repeated every 255 ms at 22 km/h (one turn: 257 ms) and every 300 ms at 37 km/h (two turns: 306 ms) (speed_frames_2026-12-11.txt in the
 * author's working files; docs/architecture/cruise_control.md section 7). An average over a whole number of turns cancels a ripple that repeats with them, at
 * any speed: the speed over the last speed.average_distance_m of travel, two turns. At low speed, where that takes long, over speed.average_max_s at most.
 *
 * How: each frame's speed is the truck's average since its frame before (esp32/vehicle/src/speed_sensor.hpp), so it covers the time back to that frame on the
 * truck's own clock. Going back from the newest frame, the distance of each is added until the whole distance (the last frame in part) or the longest time;
 * the speed is that distance over that time. It answers a change of speed about half the window later (150 ms at 37 km/h, 250 ms at 22 km/h).
 *
 * The stability control keeps the readings as they come: it judges a locked or spinning wheel by them. */
#ifndef SDV_CORE_SPEED_FILTER_HPP
#define SDV_CORE_SPEED_FILTER_HPP
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include "calibration_values.hpp"

namespace sdv::core {

class SpeedFilter {
public:
    /* The averaged speed (m/s) with the newest reading `speedMps`, sent at `readingMs` on the vehicle's own clock (the same value while it is the same frame:
     * the core sees each frame several times). `valid` false (the reading is not current): the reading is given back as it is, and the average starts again
     * from the next current one. */
    float step(bool valid, float speedMps, std::uint32_t readingMs) noexcept
    {
        if (!valid) {
            count_ = 0U;
            windowMs_ = 0U;
            return speedMps;
        }
        if ((count_ == 0U) || (readingMs != history_[newest_].atMs)) {
            add(speedMps, readingMs);
        }
        return average();
    }

    /* How long the last average reached back, in ms (two turns, or speed.average_max_s at low speed); 0 when there is none. */
    std::uint32_t windowMs() const noexcept { return windowMs_; }

private:
    struct Sample {
        std::uint32_t atMs = 0U;     // the vehicle's clock
        std::uint32_t spanMs = 0U;   // the time the speed is the average of: back to the frame before
        float mps = 0.0F;
    };
    static constexpr std::size_t kHistory = 32U;             // more than speed.average_max_s of frames 30 ms apart
    static constexpr std::uint32_t kFirstSpanMs = 30U;       // a frame without one before: the truck's usual period
    static constexpr std::uint32_t kRestartAfterMs = 1000U;  // a longer gap on the vehicle's clock (or a clock that went back): start again

    void add(float mps, std::uint32_t atMs) noexcept
    {
        std::uint32_t spanMs = kFirstSpanMs;
        if (count_ > 0U) {
            spanMs = atMs - history_[newest_].atMs;   // wraps with the vehicle's clock
            if ((spanMs == 0U) || (spanMs > kRestartAfterMs)) {
                count_ = 0U;
                spanMs = kFirstSpanMs;
            }
        }
        newest_ = (count_ == 0U) ? 0U : ((newest_ + 1U) % kHistory);
        history_[newest_] = Sample{atMs, spanMs, mps};
        count_ = std::min(count_ + 1U, kHistory);
    }

    float average() noexcept
    {
        const float distanceM = sdv::calibration::kSpeedAverageDistanceM;
        const float longestS = sdv::calibration::kSpeedAverageMaxS;
        float metres = 0.0F;
        float seconds = 0.0F;
        for (std::size_t back = 0U; back < count_; ++back) {
            const Sample& s = history_[(newest_ + kHistory - back) % kHistory];
            const float spanS = static_cast<float>(s.spanMs) / 1000.0F;
            const float toTurnS = (s.mps > 0.0F) ? ((distanceM - metres) / s.mps) : spanS;   // standing still: the whole span, it never reaches the distance
            const float takenS = std::min(std::min(spanS, toTurnS), longestS - seconds);
            metres += s.mps * takenS;
            seconds += takenS;
            if (takenS < spanS) {   // the distance or the longest time ends within this frame
                break;
            }
        }
        windowMs_ = static_cast<std::uint32_t>((seconds * 1000.0F) + 0.5F);
        return (seconds > 0.0F) ? (metres / seconds) : history_[newest_].mps;
    }

    std::array<Sample, kHistory> history_{};
    std::size_t count_ = 0U;
    std::size_t newest_ = 0U;
    std::uint32_t windowMs_ = 0U;
};

}  // namespace sdv::core
#endif
