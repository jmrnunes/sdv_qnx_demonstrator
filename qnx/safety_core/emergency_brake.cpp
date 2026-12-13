#include "emergency_brake.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "calibration_values.hpp"

namespace sdv::core {

namespace {

namespace cal = sdv::calibration;

constexpr float kStandstillMps = 0.5F;
constexpr std::uint8_t kThrottleReleasedPct = 5U;   // below this the throttle is let go
constexpr float kClearMargins = 1.5F;    // once acting, an obstacle within this many margins holds the vehicle, also standing
constexpr float kMarginToleranceM = 0.01F;   // "within the margin" includes a reading of exactly the margin (the injector's obstacle stands there)

std::uint64_t milliseconds(float seconds) noexcept
{
    return static_cast<std::uint64_t>(seconds * 1000.0F);
}

/* The nearest distance in the direction of travel; a very large one in Park and Neutral. */
float ahead(const BrakeInput& input) noexcept
{
    if (input.gear == 'D') {
        return std::min(input.cornerM[0], input.cornerM[1]);
    }
    if (input.gear == 'R') {
        return std::min(input.cornerM[2], input.cornerM[3]);
    }
    return std::numeric_limits<float>::max();
}

/* 0 at `farM` and beyond, rising in proportion to 1 at `nearM` and within. */
float ramp(float distanceM, float farM, float nearM) noexcept
{
    if (farM <= nearM) {
        return (distanceM <= nearM) ? 1.0F : 0.0F;
    }
    return std::clamp((farM - distanceM) / (farM - nearM), 0.0F, 1.0F);
}

}  // namespace

std::uint8_t pumpTopPct(std::uint8_t held) noexcept
{
    if ((held < cal::kAebOverrideMinPct) || (held > cal::kAebOverrideMaxPct)) {
        return 0U;
    }
    const std::uint32_t pumped = std::min<std::uint32_t>(held + ((held * cal::kAebOverridePumpPct) / 100U), 100U);
    const std::uint32_t clear = held + cal::kAebOverrideTolerancePct + 1U;
    return static_cast<std::uint8_t>(std::max(pumped - std::min(pumped, cal::kAebOverrideTolerancePct), clear));
}

float stoppingDistanceM(float speedMps) noexcept
{
    return (speedMps * cal::kAebReactionS) + ((speedMps * speedMps) / (2.0F * cal::kBrakeFullDecelMps2)) + cal::kAebMarginM;
}

float easeFromM(float speedMps) noexcept
{
    return cal::kAebEaseFactor * stoppingDistanceM(speedMps);
}

float easeShare(float speedMps, float distanceM) noexcept
{
    return ramp(distanceM, easeFromM(speedMps), stoppingDistanceM(speedMps));
}

float brakeShare(float speedMps, float distanceM) noexcept
{
    if (distanceM <= (cal::kAebMarginM + kMarginToleranceM)) {
        return 1.0F;
    }
    return ramp(distanceM, stoppingDistanceM(speedMps), cal::kAebMarginM);
}

/* The driver overrides a braking by pumping the throttle twice above where it was when the braking began, coming back to it each time, within the sequence
 * time. Letting go cancels, and so does taking too long; the sequence then starts again from the held throttle. */
void EmergencyBrake::watchOverride(const BrakeInput& input) noexcept
{
    const std::uint8_t top = pumpTopPct(heldPct_);
    if (!braking_ || !input.throttleKnown || (top == 0U) || (input.throttlePct < kThrottleReleasedPct)) {
        pumping_ = Pumping::AwayFromHeld;
        return;
    }
    const bool started = (pumping_ == Pumping::FirstReturn) || (pumping_ == Pumping::SecondRise) || (pumping_ == Pumping::SecondReturn);
    if (started && ((input.nowMs - sequenceFromMs_) > milliseconds(cal::kAebOverrideSequenceS))) {
        pumping_ = Pumping::AwayFromHeld;
    }
    const std::uint32_t throttle = input.throttlePct;
    const bool atTop = throttle >= top;
    const bool atHeld = (throttle <= (heldPct_ + cal::kAebOverrideTolerancePct)) && ((throttle + cal::kAebOverrideTolerancePct) >= heldPct_);
    switch (pumping_) {
        case Pumping::AwayFromHeld:
            pumping_ = atHeld ? Pumping::FirstRise : pumping_;
            break;
        case Pumping::FirstRise:
            if (atTop) {
                pumping_ = Pumping::FirstReturn;
                sequenceFromMs_ = input.nowMs;
            }
            break;
        case Pumping::FirstReturn:
            pumping_ = atHeld ? Pumping::SecondRise : pumping_;
            break;
        case Pumping::SecondRise:
            pumping_ = atTop ? Pumping::SecondReturn : pumping_;
            break;
        case Pumping::SecondReturn:
            if (atHeld) {
                pumping_ = Pumping::AwayFromHeld;
                braking_ = false;
                overrideUntilMs_ = input.nowMs + milliseconds(cal::kAebOverrideS);
            }
            break;
    }
}

/* A new sample: the throttle's scale and the brake from the distance, once it has been close for so many samples in a row; kept as they were while the
 * path has been clear for less than the release time. */
void EmergencyBrake::judge(const BrakeInput& input) noexcept
{
    const float distance = ahead(input);
    const bool moving = input.speedMps >= kStandstillMps;
    const bool holding = acting_ && (distance <= (kClearMargins * cal::kAebMarginM));   // stopped or not, in front of it: hold
    const float easing = moving ? easeShare(input.speedMps, distance) : 0.0F;
    const float braking = holding ? 1.0F : (moving ? brakeShare(input.speedMps, distance) : 0.0F);
    const bool close = (easing > 0.0F) || (braking > 0.0F);
    closeSamples_ = close ? (closeSamples_ + 1U) : 0U;
    if (!acting_ && (closeSamples_ >= cal::kAebConfirmSamples) && (input.nowMs >= overrideUntilMs_)) {
        acting_ = true;
    }
    if (close) {
        clearSinceMs_ = 0U;
        if (acting_) {
            brakePct_ = braking * 100.0F;
            scale_ = (braking > 0.0F) ? 0.0F : (1.0F - easing);
        }
    } else if (clearSinceMs_ == 0U) {
        clearSinceMs_ = input.nowMs;
    } else {
        // clear for a while already
    }
    if (acting_ && !close && ((input.nowMs - clearSinceMs_) >= milliseconds(cal::kAebClearS))) {
        acting_ = false;
    }
}

BrakeOutput EmergencyBrake::step(const BrakeInput& input) noexcept
{
    watchOverride(input);
    const bool fresh = input.dataValid && (!haveSample_ || (input.counter != counter_));
    if (!input.dataValid) {
        closeSamples_ = 0U;
        clearSinceMs_ = 0U;
        // a braking under way goes on while the vehicle was last seen moving: losing the distances is no reason to let go
        if (!braking_ || (input.speedMps < kStandstillMps)) {
            acting_ = false;
        }
    } else if (fresh) {
        haveSample_ = true;
        counter_ = input.counter;
        judge(input);
    } else {
        // the same sample again: nothing new to judge
    }
    if (input.nowMs < overrideUntilMs_) {
        acting_ = false;
    }
    if (!acting_) {
        brakePct_ = 0.0F;
        scale_ = 1.0F;
    }
    const bool wasBraking = braking_;
    braking_ = brakePct_ > 0.0F;
    if (braking_ && !wasBraking) {
        heldPct_ = input.throttleKnown ? input.throttlePct : static_cast<std::uint8_t>(0U);
        pumping_ = Pumping::FirstRise;
    }
    BrakeOutput out;
    out.brakePct = static_cast<std::uint8_t>(std::lround(std::min(brakePct_, 100.0F)));
    out.braking = out.brakePct > 0U;
    out.throttleScale = out.braking ? 0.0F : scale_;
    out.throttleCut = out.throttleScale < 0.999F;
    out.unavailable = !input.dataValid;
    out.warning = out.throttleCut && !out.braking;   // eased, not braking yet: about to
    return out;
}

}  // namespace sdv::core
