#include "corner_rangers.hpp"

#include <Arduino.h>

#include <atomic>

#include "pins.hpp"
#include "range_filter.hpp"

namespace sdv::vehicle {

namespace {

constexpr size_t kCornerCount = 4;
constexpr uint32_t kSlotMs = 25;              // one corner every slot
constexpr uint32_t kEchoTimeoutUs = 20000;    // 3.4 m there and back: fits the slot
constexpr uint32_t kCurrentMs = 500;
constexpr uint32_t kTriggerUs = 10;
constexpr uint32_t kTaskStack = 3072;
constexpr UBaseType_t kTaskPriority = 2;      // above the main loop: it sleeps almost all the time, and wakes for the echo's end
constexpr BaseType_t kTaskCore = 1;           // away from the radio's core

TaskHandle_t task = nullptr;
volatile int armed = -1;              // the corner whose echo is awaited; -1: none
volatile uint32_t echoStartUs = 0;
volatile bool echoUnderWay = false;
volatile uint32_t echoUs = 0;

std::array<std::atomic<uint32_t>, kCornerCount> rangeMm{};
std::atomic<uint32_t> allReadAtMs{0};   // when the oldest of the four was read; 0: not all yet
std::atomic<uint32_t> timeouts{0};

void IRAM_ATTR onEcho(void* arg)
{
    const int corner = static_cast<int>(reinterpret_cast<intptr_t>(arg));
    if (corner != armed) {
        return;
    }
    const uint32_t nowUs = micros();
    if (digitalRead(kRangers[static_cast<size_t>(corner)].echo) == HIGH) {
        if (!echoUnderWay) {
            echoStartUs = nowUs;
            echoUnderWay = true;
        }
        return;
    }
    if (echoUnderWay) {
        echoUs = nowUs - echoStartUs;
        echoUnderWay = false;
        armed = -1;
        BaseType_t woken = pdFALSE;
        vTaskNotifyGiveFromISR(task, &woken);
        if (woken == pdTRUE) {
            portYIELD_FROM_ISR();
        }
    }
}

/* One reading of a corner in mm at the model's size, 0 for no echo. Sleeps until the echo ends or the timeout. */
uint32_t readCorner(size_t corner)
{
    ulTaskNotifyTake(pdTRUE, 0);   // a late notification of the last corner is not this one's
    echoUnderWay = false;
    armed = static_cast<int>(corner);
    digitalWrite(kRangers[corner].trigger, HIGH);
    delayMicroseconds(kTriggerUs);
    digitalWrite(kRangers[corner].trigger, LOW);
    const TickType_t wait = pdMS_TO_TICKS((kEchoTimeoutUs / 1000U) + 1U);
    if (ulTaskNotifyTake(pdTRUE, wait) == 0) {
        armed = -1;
        timeouts.fetch_add(1);
        return 0;
    }
    if (echoUs > kEchoTimeoutUs) {
        return 0;
    }
    return (echoUs * 343U) / 2000U;   // there and back at 343 m/s
}

void run(void*)
{
    std::array<MiddleRange, kCornerCount> filters;
    std::array<uint32_t, kCornerCount> readAt{};
    TickType_t last = xTaskGetTickCount();
    size_t corner = 0;
    for (;;) {
        rangeMm[corner].store(filters[corner].add(readCorner(corner)));
        readAt[corner] = millis() | 1U;   // never zero once read
        uint32_t oldest = readAt[0];
        for (const uint32_t at : readAt) {
            oldest = ((at == 0) || (static_cast<int32_t>(at - oldest) < 0)) ? at : oldest;
        }
        allReadAtMs.store(oldest);
        corner = (corner + 1U) % kCornerCount;
        vTaskDelayUntil(&last, pdMS_TO_TICKS(kSlotMs));
    }
}

}  // namespace

bool startCornerRangers()
{
    for (size_t corner = 0; corner < kCornerCount; ++corner) {
        digitalWrite(kRangers[corner].trigger, LOW);
        pinMode(kRangers[corner].trigger, OUTPUT);
        pinMode(kRangers[corner].echo, INPUT);
    }
    if (xTaskCreatePinnedToCore(run, "corners", kTaskStack, nullptr, kTaskPriority, &task, kTaskCore) != pdPASS) {
        return false;
    }
    for (size_t corner = 0; corner < kCornerCount; ++corner) {
        attachInterruptArg(digitalPinToInterrupt(kRangers[corner].echo), onEcho, reinterpret_cast<void*>(static_cast<intptr_t>(corner)), CHANGE);
    }
    return true;
}

CornerRanges cornerRanges(uint32_t nowMs)
{
    CornerRanges out;
    for (size_t corner = 0; corner < kCornerCount; ++corner) {
        out.mm[corner] = rangeMm[corner].load();
    }
    const uint32_t at = allReadAtMs.load();
    out.current = (at != 0) && ((nowMs - at) <= kCurrentMs);
    return out;
}

uint32_t cornerTimeouts() { return timeouts.load(); }

}  // namespace sdv::vehicle
