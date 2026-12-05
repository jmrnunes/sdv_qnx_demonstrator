/* What of an ultrasonic corner's readings is passed on (C++17, no Arduino calls, so the laptop test uses it): the middle one of its last five. One or two stray
 * echoes among five are not passed on; single strays were seen on the table, and one of them braked the vehicle out of cruise control. The cost is that a real
 * change is passed on only once three of the five show it, two readings late. No echo (0) counts as farthest. */
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace sdv::vehicle {

constexpr std::size_t kRangeReadings = 5;

class MiddleRange {
public:
    uint32_t add(uint32_t mm)
    {
        last_[next_] = (mm == 0) ? UINT32_MAX : mm;
        next_ = (next_ + 1) % last_.size();
        std::array<uint32_t, kRangeReadings> sorted = last_;
        std::sort(sorted.begin(), sorted.end());
        const uint32_t middle = sorted[kRangeReadings / 2];
        return (middle == UINT32_MAX) ? 0 : middle;
    }

private:
    std::array<uint32_t, kRangeReadings> last_{{UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX}};
    std::size_t next_ = 0;
};

}  // namespace sdv::vehicle
