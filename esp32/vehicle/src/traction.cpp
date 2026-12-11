#include "traction.hpp"

#include <Arduino.h>

#include "pins.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint8_t kForwardChannel = 1;   // LEDC channels (0 is the beeper's in the bring-up build)
constexpr uint8_t kReverseChannel = 2;
constexpr uint32_t kPwmHz = 20000;       // above what the ear hears
constexpr uint8_t kResolutionBits = 10;
constexpr uint32_t kFullDuty = (1U << kResolutionBits) - 1U;

}  // namespace

void Traction::begin()
{
    digitalWrite(kMotorEnablePin, LOW);
    pinMode(kMotorEnablePin, OUTPUT);
    ledcSetup(kForwardChannel, kPwmHz, kResolutionBits);
    ledcSetup(kReverseChannel, kPwmHz, kResolutionBits);
    ledcWrite(kForwardChannel, 0);
    ledcWrite(kReverseChannel, 0);
    ledcAttachPin(kMotorForwardPin, kForwardChannel);
    ledcAttachPin(kMotorReversePin, kReverseChannel);
}

void Traction::off()
{
    ledcWrite(kForwardChannel, 0);
    ledcWrite(kReverseChannel, 0);
    digitalWrite(kMotorEnablePin, LOW);
    dutyPct_ = 0;
    shorted_ = false;
    coastPct_ = 0.0F;
    coastGear_ = 0;
}

namespace {

uint32_t dutyCounts(float pct)
{
    const float limited = (pct < 0.0F) ? 0.0F : ((pct > 100.0F) ? 100.0F : pct);
    return static_cast<uint32_t>(limited * static_cast<float>(kFullDuty) / 100.0F);
}

}  // namespace

void Traction::push(bool forward, float dutyPct)
{
    const uint32_t duty = dutyCounts(dutyPct);
    if (duty == 0U) {
        off();
        return;
    }
    ledcWrite(forward ? kForwardChannel : kReverseChannel, duty);
    ledcWrite(forward ? kReverseChannel : kForwardChannel, 0);
    digitalWrite(kMotorEnablePin, HIGH);
    dutyPct_ = forward ? static_cast<int>(dutyPct) : -static_cast<int>(dutyPct);
    shorted_ = false;    coastPct_ = 0.0F;   // the brake drove the motor: the throttle's fall starts again from 0
    coastGear_ = 0;
}

void Traction::shortBrake(float dutyPct)
{
    const uint32_t duty = dutyCounts(dutyPct);
    ledcWrite(kForwardChannel, duty);
    ledcWrite(kReverseChannel, duty);
    digitalWrite(kMotorEnablePin, HIGH);
    dutyPct_ = 0;
    shorted_ = true;    coastPct_ = 0.0F;
    coastGear_ = 0;
}

void Traction::driveRaw(int signedDutyPct)
{
    const bool forward = signedDutyPct > 0;
    const uint32_t magnitude = static_cast<uint32_t>(forward ? signedDutyPct : -signedDutyPct);
    const uint32_t pct = (magnitude > 100U) ? 100U : magnitude;
    if (pct == 0U) {
        off();
        return;
    }
    ledcWrite(forward ? kForwardChannel : kReverseChannel, pct * kFullDuty / 100U);
    ledcWrite(forward ? kReverseChannel : kForwardChannel, 0);
    digitalWrite(kMotorEnablePin, HIGH);
    dutyPct_ = forward ? static_cast<int>(pct) : -static_cast<int>(pct);
    shorted_ = false;    coastPct_ = 0.0F;
    coastGear_ = 0;
}

void Traction::drive(char gear, uint8_t throttlePct, bool allowed, uint32_t nowMs)
{
    const bool forward = (gear == 'D');
    const bool reverse = (gear == 'R');
    const uint32_t share = (throttlePct > 100U) ? 100U : throttlePct;
    const uint32_t limit = forward ? forwardLimitPct_ : reverseLimitPct_;
    const uint32_t start = forward ? forwardStartPct_ : reverseStartPct_;
    const uint32_t pct = (share == 0U) ? 0U : ((limit <= start) ? limit : (start + ((limit - start) * share / 100U)));
    if (!allowed || !(forward || reverse) || (gear != coastGear_)) {
        off();   // also forgets the fall
    }
    if (!allowed || !(forward || reverse)) {
        return;
    }
    const float seconds = (coastGear_ == gear) ? (static_cast<float>(nowMs - coastAtMs_) / 1000.0F) : 0.0F;
    const float coast = coastDown(coastPct_, static_cast<float>(pct), seconds);
    coastGear_ = gear;
    coastAtMs_ = nowMs;
    const uint32_t duty = dutyCounts(coast);
    if (duty == 0U) {
        off();
        coastGear_ = gear;   // off() forgets the gear; the next call goes on from 0 in the same gear
        return;
    }
    ledcWrite(forward ? kForwardChannel : kReverseChannel, duty);
    ledcWrite(forward ? kReverseChannel : kForwardChannel, 0);
    digitalWrite(kMotorEnablePin, HIGH);
    coastPct_ = coast;
    dutyPct_ = forward ? static_cast<int>(coast) : -static_cast<int>(coast);
    shorted_ = false;
}

}  // namespace sdv::vehicle
