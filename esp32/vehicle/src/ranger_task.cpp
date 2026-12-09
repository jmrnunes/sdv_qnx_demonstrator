#include "ranger_task.hpp"

#include <Arduino.h>

#include <atomic>

#include "range_filter.hpp"
#include "sensors.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint32_t kSlotMs = 25;        // one corner every slot: a corner does not hear another's echo, and each is read every 100 ms
constexpr uint32_t kCurrentMs = 500;
constexpr uint32_t kStackBytes = 3072;

std::array<std::atomic<uint32_t>, kCorners> rangeMm{};
std::atomic<uint32_t> readAtMs{0};   // when all four had last been read; 0: never

void run(void* /*unused*/)
{
    std::array<MiddleRange, kCorners> filters;
    std::array<uint32_t, kCorners> readAt{};
    TickType_t last = xTaskGetTickCount();
    uint8_t corner = 0;
    for (;;) {
        rangeMm[corner].store(filters[corner].add(readRangeMm(corner)));
        readAt[corner] = millis();
        uint32_t oldest = readAt[0];
        for (const uint32_t at : readAt) {
            oldest = ((at == 0) || (at < oldest)) ? at : oldest;
        }
        readAtMs.store(oldest);   // zero until every corner has been read once
        corner = static_cast<uint8_t>((corner + 1U) % kCorners);
        vTaskDelayUntil(&last, pdMS_TO_TICKS(kSlotMs));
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
    out.leftMm = rangeMm[0].load();
    out.rightMm = rangeMm[1].load();
    out.current = (at != 0) && ((nowMs - at) <= kCurrentMs);
    return out;
}

AllRanges allRanges(uint32_t nowMs)
{
    AllRanges out;
    const uint32_t at = readAtMs.load();
    for (size_t corner = 0; corner < kCorners; ++corner) {
        out.mm[corner] = rangeMm[corner].load();
    }
    out.current = (at != 0) && ((nowMs - at) <= kCurrentMs);
    return out;
}

}  // namespace sdv::vehicle
