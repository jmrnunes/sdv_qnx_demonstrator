#include "speed_sensor.hpp"

#include <Arduino.h>
#include <Wire.h>
#include <esp_timer.h>

#include <atomic>

#include "pins.hpp"
#include "sensors.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint32_t kBus1Hz = 400000;
constexpr uint16_t kBus1TimeoutMs = 5;      // alone on its bus: a reply takes well under a millisecond
constexpr uint8_t kRawAngle = 0x0C;
constexpr uint32_t kFailsBeforeBackOff = 20;
constexpr uint32_t kBackOffMs = 200;        // a sensor that does not answer is asked five times a second, not a thousand
constexpr uint32_t kTaskStack = 4096;
constexpr UBaseType_t kTaskPriority = 3;    // above the main loop (1): the reads must not wait for it
constexpr BaseType_t kTaskCore = 1;

std::atomic<int32_t> total{0};
std::atomic<uint32_t> readCount{0};
std::atomic<uint32_t> failCount{0};
std::atomic<float> lastSampleSize{0.0F};
std::atomic<int8_t> lastSampleDirection{0};
TaskHandle_t readTaskHandle = nullptr;

/* The timer's callback (esp_timer's task): wakes the reading task. */
void onReadTimer(void*)
{
    xTaskNotifyGive(readTaskHandle);
}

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
    int previous = -1;
    uint32_t previousUs = 0;
    int8_t direction = 0;
    uint32_t failsInARow = 0;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        uint16_t counts = 0;
        if (!readRaw(counts)) {
            failCount.fetch_add(1);
            if (++failsInARow > kFailsBeforeBackOff) {
                vTaskDelay(pdMS_TO_TICKS(kBackOffMs));
                ulTaskNotifyTake(pdTRUE, 0);   // the wakes missed meanwhile do not count
            }
            continue;
        }
        const uint32_t nowUs = static_cast<uint32_t>(micros());
        failsInARow = 0;
        if (previous >= 0) {
            const int step = unwrapStep(previous, counts);
            total.fetch_add(step);
            const float speed = sampleSpeed(step, nowUs - previousUs, direction);
            lastSampleSize.store((speed < 0.0F) ? -speed : speed);
            lastSampleDirection.store((speed > 0.5F) ? static_cast<int8_t>(1) : ((speed < -0.5F) ? static_cast<int8_t>(-1) : static_cast<int8_t>(0)));
        }
        previous = counts;
        previousUs = nowUs;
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
    if (xTaskCreatePinnedToCore(readTask, "speed", kTaskStack, nullptr, kTaskPriority, &readTaskHandle, kTaskCore) != pdPASS) {
        return false;
    }
    esp_timer_create_args_t timer{};
    timer.callback = onReadTimer;
    timer.name = "speed";
    esp_timer_handle_t handle = nullptr;
    return (esp_timer_create(&timer, &handle) == ESP_OK) && (esp_timer_start_periodic(handle, kReadPeriodUs) == ESP_OK);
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

float SpeedSensor::sampleSize() const { return lastSampleSize.load(); }
int8_t SpeedSensor::sampleDirection() const { return lastSampleDirection.load(); }
uint32_t SpeedSensor::reads() const { return readCount.load(); }
uint32_t SpeedSensor::fails() const { return failCount.load(); }

}  // namespace sdv::vehicle
