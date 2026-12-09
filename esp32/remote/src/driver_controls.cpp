/* See driver_controls.hpp. */
#include "driver_controls.hpp"

#include <Arduino.h>

#include "sim_signals.hpp"

namespace sdv::remote {

namespace {

constexpr int kSdaPin = 22;   // as wired on 2026-12-06 (the first plan had SDA on 21)
constexpr int kSclPin = 21;
constexpr uint8_t kJoyXPin = 32;       // ADC1: ADC2 cannot be read while the radio is in use
constexpr uint8_t kJoyYPin = 33;
constexpr uint8_t kJoyPressPin = 14;   // to ground when pressed, internal pull-up

/* The joystick's push as the bit of the frame's buttons byte that the safety core takes for it (body_controls.cpp): up and down are the two blinkers. */
uint8_t buttonOf(JoyPush push)
{
    switch (push) {
    case JoyPush::LeftBlinker:
        return sdv::sim::kButtonJoyUp;
    case JoyPush::RightBlinker:
        return sdv::sim::kButtonJoyDown;
    case JoyPush::LowBeam:
        return sdv::sim::kButtonJoyForward;
    case JoyPush::HighBeam:
        return sdv::sim::kButtonJoyBack;
    case JoyPush::None:
    default:
        break;
    }
    return 0;
}

}  // namespace

bool DriverControls::begin()
{
    pinMode(kJoyPressPin, INPUT_PULLUP);
    return adc_.begin(kSdaPin, kSclPin);
}

bool DriverControls::fresh(uint8_t channel, uint32_t nowMs) const
{
    return average_[channel].full() && ((nowMs - readAtMs_[channel]) < kStaleMs);
}

void DriverControls::step(uint32_t nowMs, Demands& demands)
{
    uint8_t channel = 0;
    int16_t raw = 0;
    if (adc_.step(channel, raw)) {
        average_[channel].add(raw);
        readAtMs_[channel] = nowMs;
    }
    bool ok = false;
    // A control that is not read, or reads beyond what it can give, asks for nothing: no steering, no pedal; the gear stays as it was.
    demands.steeringPct = static_cast<int8_t>(fresh(0, nowMs) ? steeringPct(average_[0].value(), ok) : 0);
    int throttle = 0;
    int brake = 0;
    if (fresh(1, nowMs)) {
        pedalPct(average_[1].value(), throttle, brake, ok);
    }
    demands.throttlePct = static_cast<uint8_t>(throttle);
    demands.brakePct = static_cast<uint8_t>(brake);
    demands.trimPct = static_cast<int8_t>(fresh(3, nowMs) ? trimPct(average_[3].value(), ok) : 0);   // not read, or not the trim's reading: no trim
    gear_.update(average_[2].value(), fresh(2, nowMs), nowMs);
    demands.gear = gear_.gear();
    const uint8_t push = buttonOf(joystick_.update(analogRead(kJoyXPin), analogRead(kJoyYPin), nowMs));
    if (push != 0) {
        demands.joystick = push;
        demands.joystickAtMs = nowMs;
        ++pushes_;
        lastPush_ = push;
    }
    demands.joystickHeld = (joystick_.held() == JoyPush::HighBeam) ? sdv::sim::kButtonJoyBack : static_cast<uint8_t>(0);
    demands.horn = digitalRead(kJoyPressPin) == LOW;
}

void DriverControls::print(uint32_t nowMs) const
{
    bool steerOk = false;
    bool pedalOk = false;
    bool gearOk = false;
    int throttle = 0;
    int brake = 0;
    const int steer = steeringPct(average_[0].value(), steerOk);
    pedalPct(average_[1].value(), throttle, brake, pedalOk);
    const char zone = gearOf(average_[2].value(), gearOk);
    Serial.printf("controls (average of %u readings; failed transfers %lu)\n", static_cast<unsigned>(kAverageSamples), static_cast<unsigned long>(adc_.transferFailures()));
    Serial.printf("  A0 steering  %5d  %+4d %%      %s%s\n", average_[0].value(), steer, steerOk ? "ok" : "OUT OF RANGE", fresh(0, nowMs) ? "" : "  not read");
    Serial.printf("  A1 throttle/brake %5d  throttle %3d %%  brake %3d %%  %s%s\n", average_[1].value(), throttle, brake, pedalOk ? "ok" : "OUT OF RANGE", fresh(1, nowMs) ? "" : "  not read");
    Serial.printf("  A2 gear lever %5d  zone %c  asked %c  %s%s\n", average_[2].value(), zone, gear_.gear(), gearOk ? "ok" : "OUT OF RANGE", fresh(2, nowMs) ? "" : "  not read");
    bool trimOk = false;
    const int trim = trimPct(average_[3].value(), trimOk);
    Serial.printf("  A3 trim      %5d  %+4d %%      %s%s\n", average_[3].value(), trim, trimOk ? "ok" : "OUT OF RANGE", fresh(3, nowMs) ? "" : "  not read");
    Serial.printf("  joystick X %4d  Y %4d  press %s  (pushes: left blinker X above %d, right blinker X below %d, low beam Y above %d, high beam Y below %d)\n", analogRead(kJoyXPin),
                  analogRead(kJoyYPin), (digitalRead(kJoyPressPin) == LOW) ? "PRESSED" : "-", kJoyPushHigh, kJoyPushLow, kJoyPushHigh, kJoyPushLow);
    Serial.printf("  joystick pushes given since start: %lu, the last one frame bit 0x%02X\n", static_cast<unsigned long>(pushes_), static_cast<unsigned>(lastPush_));
}

}  // namespace sdv::remote
