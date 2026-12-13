/* How fast the obstacle ahead comes closer, measured from its distance (C++17, no operating system calls, no heap). Shared by cruise control's following
 * (cruise.cpp) and emergency braking (emergency_brake.cpp, since 2026-12-12; before, it assumed every obstacle stood still). A new distance sample is kept at
 * most every kSampleApartMs, from a new vehicle frame; the closing speed is taken over at least kWindowMs of the same obstacle, from the youngest sample that
 * old: positive while the obstacle comes closer, negative while it draws away. A jump of more than kJumpM between two samples is another obstacle (or one that
 * came or went): the measure starts again. Beyond `rangeM` nothing is measured. Taken out of cruise.cpp unchanged (emergency braking used it for a day,
 * 2026-12-12, and judges by own speed again: emergency_brake.hpp). */
#ifndef SDV_CORE_CLOSING_SPEED_HPP
#define SDV_CORE_CLOSING_SPEED_HPP
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace sdv::core {

class ClosingSpeed {
public:
    static constexpr std::uint64_t kSampleApartMs = 100U;
    static constexpr std::uint64_t kWindowMs = 1000U;
    static constexpr float kJumpM = 3.0F;

    explicit ClosingSpeed(float rangeM) noexcept : rangeM_(rangeM) {}

    /* The closing speed in m/s with the newest distance `aheadM` of the frame numbered `counter`, at `nowMs`; `known` false until there is a window of it. */
    float step(float aheadM, std::uint32_t counter, std::uint64_t nowMs, bool& known) noexcept
    {
        known = false;
        if (aheadM > rangeM_) {
            samples_ = 0U;
            return 0.0F;
        }
        const bool fresh = (samples_ == 0U) || ((counter != counter_) && ((nowMs - history_[(samples_ - 1U) % kHistory].atMs) >= kSampleApartMs));
        if (fresh) {
            if ((samples_ > 0U) && (std::max(aheadM - history_[(samples_ - 1U) % kHistory].m, history_[(samples_ - 1U) % kHistory].m - aheadM) > kJumpM)) {
                samples_ = 0U;
            }
            history_[samples_ % kHistory] = Sample{nowMs, aheadM};
            ++samples_;
            counter_ = counter;
        }
        const Sample& newest = history_[(samples_ - 1U) % kHistory];
        const std::size_t held = std::min(samples_, kHistory);
        for (std::size_t back = 1U; back < held; ++back) {   // the youngest sample old enough
            const Sample& old = history_[(samples_ - 1U - back) % kHistory];
            if ((newest.atMs - old.atMs) >= kWindowMs) {
                known = true;
                return (old.m - newest.m) / (static_cast<float>(newest.atMs - old.atMs) / 1000.0F);
            }
        }
        return 0.0F;
    }

    /* Forget what was measured. */
    void reset() noexcept { samples_ = 0U; }

private:
    static constexpr std::size_t kHistory = 16U;
    struct Sample {
        std::uint64_t atMs = 0U;
        float m = 0.0F;
    };
    float rangeM_;
    std::array<Sample, kHistory> history_{};
    std::size_t samples_ = 0U;
    std::uint32_t counter_ = 0U;
};

}  // namespace sdv::core
#endif
