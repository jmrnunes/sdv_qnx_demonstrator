/* Dummy vehicle: sends made-up vehicle state over the radio, 20 times a second, so the link and the safety core can be tested before the real
 * vehicle and its sensors exist (docs/plan/three_week_plan.md, week 1). Its console (USB, 115200) is free for text.
 *
 * Payload of type 1, "dummy vehicle state" (the real one comes from the signal tables of vehicle_api.md): four corner distances in mm (u16 each),
 * speed in mm/s (u16), flags (u8, bit 0 = valid). Every value is a function of the time, so a receiver can check what it should have seen. */
#include <Arduino.h>

#include <array>

#include "frame.hpp"
#include "golden.hpp"
#include "radio.hpp"

using namespace sdv::link;
using namespace sdv::esp32;

namespace {

constexpr uint32_t kBaud = 115200;
constexpr uint8_t kLedPin = 2;
constexpr uint8_t kVehicleUnit = 1;
constexpr uint8_t kTypeDummyVehicleState = 1;
constexpr uint32_t kPeriodMs = 50;

uint32_t counter = 0;
uint32_t lastSendMs = 0;

/* A triangle wave between lowValue and highValue (in the unit of the signal: mm for a distance, mm/s for the speed) with the given period:
 * a distance that closes and opens again. */
uint16_t triangle(uint32_t timeMs, uint32_t periodMs, uint16_t lowValue, uint16_t highValue)
{
    const uint32_t phaseMs = timeMs % periodMs;
    const uint32_t halfMs = periodMs / 2;
    const uint32_t upMs = phaseMs < halfMs ? phaseMs : periodMs - phaseMs;
    return static_cast<uint16_t>(lowValue + (static_cast<uint32_t>(highValue - lowValue) * upMs) / halfMs);
}

void sendState(uint32_t nowMs)
{
    Frame f;
    f.unit = kVehicleUnit;
    f.type = kTypeDummyVehicleState;
    f.counter = counter++;
    f.timestampMs = nowMs;
    f.length = 11;
    putLe16(f.payload.data() + 0, triangle(nowMs, 8000, 150, 2000));
    putLe16(f.payload.data() + 2, triangle(nowMs, 10000, 150, 2000));
    putLe16(f.payload.data() + 4, triangle(nowMs, 12000, 150, 2000));
    putLe16(f.payload.data() + 6, triangle(nowMs, 14000, 150, 2000));
    putLe16(f.payload.data() + 8, triangle(nowMs, 20000, 0, 1500));
    f.payload[10] = 1;
    std::array<uint8_t, kMaxRawSize> raw{};
    const size_t n = encodeRaw(f, raw.data(), raw.size());
    const bool sent = n != 0 && radioSend(raw.data(), n);
    digitalWrite(kLedPin, sent ? HIGH : LOW);
}

}  // namespace

void setup()
{
    pinMode(kLedPin, OUTPUT);
    Serial.begin(kBaud);
    delay(300);
    Serial.printf("dummy vehicle: golden frame check on this chip: %s\n", golden::check() ? "PASS" : "FAIL");
    Serial.printf("dummy vehicle: radio start: %s\n", radioStart(nullptr) ? "ok" : "FAILED");
}

void loop()
{
    const uint32_t nowMs = millis();
    if (nowMs - lastSendMs >= kPeriodMs) {
        lastSendMs = nowMs;
        sendState(nowMs);
        if (counter % 40 == 0) {
            Serial.printf("dummy vehicle: sent %lu frames\n", static_cast<unsigned long>(counter));
        }
    }
    delay(1);
}
