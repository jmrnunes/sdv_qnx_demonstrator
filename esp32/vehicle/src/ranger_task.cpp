#include "ranger_task.hpp"

#include <Arduino.h>

#include <atomic>

#include "range_filter.hpp"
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

void run(void* /*unused*/)
{
    MiddleRange left;
    MiddleRange right;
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
