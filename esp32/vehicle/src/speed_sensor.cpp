#include "speed_sensor.hpp"

#include <Arduino.h>
#include <Wire.h>

#include <atomic>

#include "pins.hpp"
#include "sensors.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint32_t kBus1Hz = 400000;
constexpr uint16_t kBus1TimeoutMs = 5;      // alone on its bus: a reply takes well under a millisecond
constexpr uint8_t kRawAngle = 0x0C;
constexpr uint32_t kFailsBeforeBackOff = 20;
constexpr uint32_t kBackOffMs = 200;        // a sensor that does not answer is asked five times a second, not five hundred
constexpr uint32_t kTaskStack = 4096;
constexpr UBaseType_t kTaskPriority = 3;    // above the main loop (1): the 2 ms reads must not wait for it
constexpr BaseType_t kTaskCore = 1;

std::atomic<int32_t> total{0};
std::atomic<uint32_t> readCount{0};
std::atomic<uint32_t> failCount{0};

bool readRaw(uint16_t& counts)
{
    Wire1.beginTransmission(kSpeedAddress);
    Wire1.write(kRawAngle);
    if (Wire1.endTransmission(false) != 0) {
        return false;
    }
    if (Wire1.requestFrom(static_cast<int>(kSpeedAddress), 2) != 2) {
        return false;
    }
    const uint16_t high = static_cast<uint16_t>(Wire1.read());
    const uint16_t low = static_cast<uint16_t>(Wire1.read());
    counts = static_cast<uint16_t>(((high << 8) | low) & 0x0FFF);
    return true;
}

void readTask(void*)
{
    TickType_t last = xTaskGetTickCount();
    int previous = -1;
    uint32_t failsInARow = 0;
    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(SpeedSensor::kReadPeriodMs));
        uint16_t counts = 0;
        if (!readRaw(counts)) {
            failCount.fetch_add(1);
            if (++failsInARow > kFailsBeforeBackOff) {
                vTaskDelay(pdMS_TO_TICKS(kBackOffMs));
                last = xTaskGetTickCount();
            }
            continue;
        }
        failsInARow = 0;
        if (previous >= 0) {
            total.fetch_add(unwrapStep(previous, counts));
        }
        previous = counts;
        readCount.fetch_add(1);
    }
}

}  // namespace

bool SpeedSensor::begin()
{
    Wire1.begin(kSdaBus1, kSclBus1, kBus1Hz);
    Wire1.setTimeOut(kBus1TimeoutMs);
    ShaftAngle shaft;
    if (!readShaftAngle(Wire1, shaft)) {
        return false;
    }
    magnet_ = shaft.magnet;
    windowAtMs_ = millis();
    return xTaskCreatePinnedToCore(readTask, "speed", kTaskStack, nullptr, kTaskPriority, nullptr, kTaskCore) == pdPASS;
}

bool SpeedSensor::speed(uint32_t nowMs, float& mps)
{
    if (readCount.load() == 0) {
        return false;
    }
    const int32_t t = total.load();
    mps = wheelSpeedMps(t - windowTotal_, static_cast<float>(nowMs - windowAtMs_) / 1000.0F);
    windowTotal_ = t;
    windowAtMs_ = nowMs;
    return true;
}

uint32_t SpeedSensor::reads() const { return readCount.load(); }
uint32_t SpeedSensor::fails() const { return failCount.load(); }

}  // namespace sdv::vehicle
