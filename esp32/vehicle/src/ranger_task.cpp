#include "ranger_task.hpp"

#include <Arduino.h>

#include <algorithm>
#include <array>
#include <atomic>

#include "sensors.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint8_t kFrontLeft = 0;
constexpr uint8_t kFrontRight = 1;
constexpr uint32_t kQuietMs = 20;       // between two corners, so that one does not hear the other's echo
constexpr uint32_t kCurrentMs = 500;
constexpr uint32_t kStackBytes = 3072;

std::atomic<uint32_t> leftMm{0};
std::atomic<uint32_t> rightMm{0};
std::atomic<uint32_t> readAtMs{0};   // when both had last been read; 0: never

/* The middle one of a corner's last three readings: a single stray echo, seen on the bench as 17 cm with nothing there, is not passed on. The cost is one
 * reading of delay (about 50 to 100 ms) before a real change is seen. No echo (0) counts as farthest. */
class Middle {
public:
    uint32_t add(uint32_t mm)
    {
        last_[next_] = (mm == 0) ? UINT32_MAX : mm;
        next_ = (next_ + 1) % last_.size();
        std::array<uint32_t, 3> sorted = last_;
        std::sort(sorted.begin(), sorted.end());
        return (sorted[1] == UINT32_MAX) ? 0 : sorted[1];
    }

private:
    std::array<uint32_t, 3> last_{{UINT32_MAX, UINT32_MAX, UINT32_MAX}};
    size_t next_ = 0;
};

void run(void* /*unused*/)
{
    Middle left;
    Middle right;
    for (;;) {
        leftMm.store(left.add(readRangeMm(kFrontLeft)));
        vTaskDelay(pdMS_TO_TICKS(kQuietMs));
        rightMm.store(right.add(readRangeMm(kFrontRight)));
        readAtMs.store(millis());
        vTaskDelay(pdMS_TO_TICKS(kQuietMs));
    }
}

}  // namespace

bool startRangerTask()
{
    return xTaskCreatePinnedToCore(run, "rangers", kStackBytes, nullptr, 1, nullptr, 0) == pdPASS;
}

FrontRanges frontRanges(uint32_t nowMs)
{
    FrontRanges out;
    const uint32_t at = readAtMs.load();
    out.leftMm = leftMm.load();
    out.rightMm = rightMm.load();
    out.current = (at != 0) && ((nowMs - at) <= kCurrentMs);
    return out;
}

}  // namespace sdv::vehicle
