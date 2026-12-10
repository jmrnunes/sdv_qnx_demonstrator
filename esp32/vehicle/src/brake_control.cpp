#include "brake_control.hpp"

#include <cmath>

namespace sdv::vehicle {

namespace {

constexpr float kTickS = static_cast<float>(BrakeControl::kTickMs) / 1000.0F;

float clampPct(float value)
{
    return (value < 0.0F) ? 0.0F : ((value > 100.0F) ? 100.0F : value);
}

/* `value` moved toward `target` by at most `step`. */
float follow(float value, float target, float step)
{
    const float delta = target - value;
    if (delta > step) {
        return value + step;
    }
    if (delta < -step) {
        return value - step;
    }
    return target;
}

int8_t signOf(float value)
{
    return (value > 0.0F) ? static_cast<int8_t>(1) : ((value < 0.0F) ? static_cast<int8_t>(-1) : static_cast<int8_t>(0));
}

}  // namespace

float SpeedDirection::filter(float mps)
{
    const int8_t sample = signOf(mps);
    if (std::fabs(mps) < kLockMps) {
        direction_ = sample;
        return mps;
    }
    if ((direction_ != 0) && (sample != 0) && (sample != direction_)) {
        return std::fabs(mps) * static_cast<float>(direction_);
    }
    if (sample != 0) {
        direction_ = sample;
    }
    return mps;
}

void BrakeControl::reset()
{
    dutyPct_ = 0.0F;
    authorityPct_ = 100.0F;
    pushing_ = false;
    timedOut_ = false;
    startDirection_ = 0;
    startAccelMps2_ = 0.0F;
    pulseFired_ = false;
    pulseOn_ = false;
}

BrakeOutput BrakeControl::step(const BrakeInput& in)
{
    if (in.brakePct <= kReleasePct) {
        reset();
    }
    if ((in.brakePct == 0) || ((in.gear != 'D') && (in.gear != 'R'))) {
        return BrakeOutput{};   // P and N: the motor coasts whatever the brake
    }

    const bool moving = std::fabs(in.speedMps) >= kStopMps;
    if (moving) {
        if (!pushing_) {
            pushing_ = true;
            pushStartMs_ = in.nowMs;
            startAccelMps2_ = in.accelXMps2;
        }
        if ((startDirection_ == 0) && (in.direction != 0)) {
            startDirection_ = in.direction;
        }
        if ((in.nowMs - pushStartMs_) > kMaxContinuousMs) {
            timedOut_ = true;
        }
    } else {
        pushing_ = false;   // stopped: a new bounded stretch starts if the truck moves again during this brake
    }

    const bool overshot = moving && (startDirection_ != 0) && (in.direction != 0) && (in.direction != startDirection_);
    authorityPct_ = clampPct(authorityPct_ + ((overshot ? -kAuthorityBackoffPctPerS : kAuthorityReapplyPctPerS) * kTickS));

    const float asked = (static_cast<float>(in.brakePct) / 100.0F) * kThrustMaxPct;
    const float cap = (authorityPct_ / 100.0F) * kThrustMaxPct;
    const float target = (moving && !timedOut_) ? ((asked < cap) ? asked : cap) : 0.0F;
    dutyPct_ = follow(dutyPct_, target, kThrustRampPctPerS * kTickS);

    const bool forceSeen = ((startAccelMps2_ > kPulseAccelMps2) && (in.accelXMps2 > kPulseAccelMps2)) ||
                           ((startAccelMps2_ < -kPulseAccelMps2) && (in.accelXMps2 < -kPulseAccelMps2));
    if (overshot && (authorityPct_ <= 0.0F) && forceSeen && !pulseFired_) {
        pulseFired_ = true;
        pulseOn_ = true;
        pulseStartMs_ = in.nowMs;
    }
    if (pulseOn_ && ((in.nowMs - pulseStartMs_) > kPulseMs)) {
        pulseOn_ = false;
    }

    if (pulseOn_) {
        return BrakeOutput{BrakeDrive::Short, kPulseDutyPct};
    }
    if (dutyPct_ > 0.0F) {
        return BrakeOutput{BrakeDrive::Thrust, dutyPct_};
    }
    return BrakeOutput{};
}

}  // namespace sdv::vehicle
