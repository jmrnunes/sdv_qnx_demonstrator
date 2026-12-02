#include "emergency_brake.hpp"

#include <algorithm>
#include <limits>

#include "calibration_values.hpp"

namespace sdv::core {

namespace {

namespace cal = sdv::calibration;

constexpr float kStandstillMps = 0.5F;
constexpr std::uint8_t kThrottleReleasedPct = 5U;   // below this the throttle is let go
constexpr float kClearExtraM = 0.5F;     // the path is clear again beyond the stopping distance and this
constexpr float kClearMargins = 1.5F;    // and beyond this many margins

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

BrakeOutput EmergencyBrake::step(const BrakeInput& input) noexcept
{
    watchOverride(input);
    const bool fresh = input.dataValid && (!haveSample_ || (input.counter != counter_));
    if (!input.dataValid) {
        closeSamples_ = 0U;
        clearSinceMs_ = 0U;
        // a braking under way goes on while the vehicle was last seen moving: losing the distances is no reason to let go
        braking_ = braking_ && (input.speedMps >= kStandstillMps);
    } else if (fresh) {
        haveSample_ = true;
        counter_ = input.counter;
        const float distance = ahead(input);
        const float needed = stoppingDistanceM(input.speedMps);
        const bool close = (input.speedMps >= kStandstillMps) && (distance <= needed);
        closeSamples_ = close ? (closeSamples_ + 1U) : 0U;
        if (!braking_ && (closeSamples_ >= cal::kAebConfirmSamples) && (input.nowMs >= overrideUntilMs_)) {
            braking_ = true;
            heldPct_ = input.throttleKnown ? input.throttlePct : static_cast<std::uint8_t>(0U);
            pumping_ = Pumping::FirstRise;
        }
        const bool clear = distance > std::max(needed + kClearExtraM, kClearMargins * cal::kAebMarginM);
        if (!clear) {
            clearSinceMs_ = 0U;
        } else if (clearSinceMs_ == 0U) {
            clearSinceMs_ = input.nowMs;
        }
    }
    if (braking_ && (clearSinceMs_ != 0U) && ((input.nowMs - clearSinceMs_) >= milliseconds(cal::kAebClearS))) {
        braking_ = false;
    }
    return BrakeOutput{braking_, !input.dataValid};
}

}  // namespace sdv::core
