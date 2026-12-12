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
constexpr float kClearExtraM = 0.5F;     // the path is clear again beyond the stopping distance and this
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

float brakeShareNeeded(float closingMps, float distanceM) noexcept
{
    if (closingMps <= 0.0F) {
        return 0.0F;
    }
    const float room = distanceM - cal::kAebMarginM - (closingMps * cal::kAebReactionS);
    if (room <= 0.0F) {
        return std::numeric_limits<float>::max();
    }
    return ((closingMps * closingMps) / (2.0F * room)) / cal::kBrakeFullDecelMps2;
}

float actionDistanceM(float closingMps) noexcept
{
    return std::max(cal::kAebMarginM + (closingMps * cal::kAebGapS), stoppingDistanceM(closingMps));
}

float warningDistanceM(float closingMps) noexcept
{
    const float action = actionDistanceM(closingMps);
    return std::max(cal::kAebWarnDistanceFactor * action, action + (closingMps * cal::kAebWarnLeadS));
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

/* The warning starts like the brake (so many close samples in a row, while moving) at the larger distance, at the closing speed, and ends when the obstacle
 * has been beyond it, or the vehicle has stood, for as long as the brake takes to let go. */
void EmergencyBrake::watchWarning(const BrakeInput& input, float distance, float closingMps) noexcept
{
    const bool within = (input.speedMps >= kStandstillMps) && (closingMps > 0.0F) && (distance <= warningDistanceM(closingMps));
    warnSamples_ = within ? (warnSamples_ + 1U) : 0U;
    if (warnSamples_ >= cal::kAebConfirmSamples) {
        warning_ = true;
    }
    if (within) {
        warnClearSinceMs_ = 0U;
    } else if (warnClearSinceMs_ == 0U) {
        warnClearSinceMs_ = input.nowMs;
    }
    if (warning_ && !within && ((input.nowMs - warnClearSinceMs_) >= milliseconds(cal::kAebClearS))) {
        warning_ = false;
    }
}

/* A new sample: the three steps (gap, progressive brake, too close) from the distance, own speed and the closing speed. */
void EmergencyBrake::judge(const BrakeInput& input) noexcept
{
    const float distance = ahead(input);
    bool known = false;
    const float measured = closing_.step(distance, input.counter, input.nowMs, known);
    // the measured closing speed is trusted once the obstacle has kept its distance (or drawn away) for aeb.steady_s; until then it counts as standing
    // still, or as coming towards us if it measures faster than that
    const bool keeping = known && (measured < cal::kAebSteadyClosingMps);
    steadySinceMs_ = keeping ? ((steadySinceMs_ == 0U) ? input.nowMs : steadySinceMs_) : 0U;
    const bool trusted = keeping && ((input.nowMs - steadySinceMs_) >= milliseconds(cal::kAebSteadyS));
    const float closing = trusted ? measured : std::max(input.speedMps, known ? measured : 0.0F);
    watchWarning(input, distance, closing);
    const bool moving = input.speedMps >= kStandstillMps;
    const bool holding = acting_ && (distance <= (kClearMargins * cal::kAebMarginM));   // stopped or not, in front of it: hold
    const bool tooClose = (moving || holding) && (distance <= (cal::kAebMarginM + kMarginToleranceM));
    cut_ = moving && (closing > 0.0F) && (distance < (cal::kAebMarginM + (closing * cal::kAebGapS)));   // a slower vehicle, one coming towards us
    const float share = moving ? brakeShareNeeded(closing, distance) : 0.0F;
    urgent_ = tooClose || (share >= 1.0F) || (holding && !moving);
    const float target = urgent_ ? 100.0F : (cut_ ? std::min(share * 100.0F, 100.0F) : 0.0F);   // the brake builds only inside the gap
    const bool close = cut_ || (target > 0.0F) || holding;
    closeSamples_ = close ? (closeSamples_ + 1U) : 0U;
    if (!acting_ && (closeSamples_ >= cal::kAebConfirmSamples) && (input.nowMs >= overrideUntilMs_)) {
        acting_ = true;
    }
    if (close) {
        clearSinceMs_ = 0U;
        targetPct_ = target;
    } else if (clearSinceMs_ == 0U) {
        clearSinceMs_ = input.nowMs;
    } else {
        // clear for a while already
    }
    if (acting_ && !close && ((input.nowMs - clearSinceMs_) >= milliseconds(cal::kAebClearS))) {
        acting_ = false;
        targetPct_ = 0.0F;
        cut_ = false;
    }
}

BrakeOutput EmergencyBrake::step(const BrakeInput& input) noexcept
{
    watchOverride(input);
    const bool fresh = input.dataValid && (!haveSample_ || (input.counter != counter_));
    if (!input.dataValid) {
        closeSamples_ = 0U;
        clearSinceMs_ = 0U;
        warning_ = false;   // without the path there is nothing to warn of: the driver is told that the function cannot see
        warnSamples_ = 0U;
        warnClearSinceMs_ = 0U;
        closing_.reset();
        steadySinceMs_ = 0U;
        // a braking under way goes on while the vehicle was last seen moving: losing the distances is no reason to let go
        if (!braking_ || (input.speedMps < kStandstillMps)) {
            acting_ = false;
            targetPct_ = 0.0F;
            cut_ = false;
        }
    } else if (fresh) {
        haveSample_ = true;
        counter_ = input.counter;
        judge(input);
    } else {
        // the same sample again: the brake only moves towards its target
    }
    if (input.nowMs < overrideUntilMs_) {
        acting_ = false;
        targetPct_ = 0.0F;
        cut_ = false;
    }
    const float wanted = acting_ ? targetPct_ : 0.0F;
    const float dtS = (lastMs_ == 0U) ? 0.0F : (static_cast<float>(input.nowMs - lastMs_) / 1000.0F);
    lastMs_ = input.nowMs;
    if ((wanted <= brakePct_) || urgent_) {
        brakePct_ = wanted;   // down at once, and up at once when it is late
    } else {
        brakePct_ = std::min(wanted, brakePct_ + (cal::kAebBrakeRisePctPerS * std::min(dtS, 0.1F)));
    }
    const bool wasBraking = braking_;
    braking_ = brakePct_ > 0.0F;
    if (braking_ && !wasBraking) {
        heldPct_ = input.throttleKnown ? input.throttlePct : static_cast<std::uint8_t>(0U);
        pumping_ = Pumping::FirstRise;
    }
    BrakeOutput out;
    out.braking = braking_;
    out.brakePct = static_cast<std::uint8_t>(std::lround(std::min(brakePct_, 100.0F)));
    out.braking = out.brakePct > 0U;
    out.throttleCut = (acting_ && cut_) || out.braking;
    out.unavailable = !input.dataValid;
    out.warning = warning_ && !out.braking && (input.nowMs >= overrideUntilMs_);
    return out;
}

}  // namespace sdv::core
