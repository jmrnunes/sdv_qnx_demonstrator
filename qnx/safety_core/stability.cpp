#include "stability.hpp"

#include <algorithm>
#include <cmath>

#include "calibration_values.hpp"

namespace sdv::core {

namespace {

namespace cal = sdv::calibration;

constexpr float kPi = 3.14159265F;
constexpr float kStandstillMps = 0.5F;     // a speed below this says "standing"
constexpr float kLockHoldS = 1.0F;         // a speed that fell impossibly fast is not trusted this long
constexpr float kSpinHoldS = 3.0F;         // nor one that rose without the acceleration, unless it comes down before
constexpr float kTimingJitterS = 0.005F;   // cycles are not exact: a confirmation time of two cycles must not need a third for a millisecond
constexpr float kRearDeadbandRad = 0.01F;  // smaller rear angles do not count as a direction

constexpr float radians(float degrees) noexcept
{
    return degrees * (kPi / 180.0F);
}

std::uint64_t milliseconds(float seconds) noexcept
{
    return static_cast<std::uint64_t>(seconds * 1000.0F);
}

/* First-order low pass: how far the value moves towards its input in `dtS` with the time constant `tauS`. */
float blend(float dtS, float tauS) noexcept
{
    return (tauS <= 0.0F) ? 1.0F : (dtS / (tauS + dtS));
}

float sampleSeconds(std::uint32_t now, std::uint32_t before) noexcept
{
    const std::uint32_t elapsed = now - before;
    return ((elapsed == 0U) || (elapsed > 500U)) ? 0.05F : (static_cast<float>(elapsed) / 1000.0F);
}

float wrap(float angle) noexcept
{
    while (angle > kPi) {
        angle -= 2.0F * kPi;
    }
    while (angle < -kPi) {
        angle += 2.0F * kPi;
    }
    return angle;
}

float towards(float from, float to, float step) noexcept
{
    return (to > from) ? std::min(from + step, to) : std::max(from - step, to);
}

bool within(float value, float limit) noexcept
{
    return std::isfinite(value) && (std::fabs(value) <= limit);
}

}  // namespace

void Stability::takeSpeed(const StabilityInput& input) noexcept
{
    if (!input.speedValid || (haveSpeed_ && (input.speedCounter == speedCounter_))) {
        return;
    }
    if (haveSpeed_) {
        const float dtS = sampleSeconds(input.speedTimeMs, speedTimeMs_);
        const float change = (input.speedMps - speedMps_) / dtS;
        if (-change > cal::kStabilityLockDecelMps2) {
            lockUntilMs_ = input.nowMs + milliseconds(kLockHoldS);
        }
        axExpected_ += blend(dtS, cal::kStabilityFilterS) * (change - axExpected_);
        if (!spinning_ && ((axExpected_ - ax_) > cal::kStabilityWheelspinMps2)) {
            spinning_ = true;
            spinOnsetMps_ = speedMps_;
            spinUntilMs_ = input.nowMs + milliseconds(kSpinHoldS);
        }
    }
    haveSpeed_ = true;
    speedCounter_ = input.speedCounter;
    speedTimeMs_ = input.speedTimeMs;
    speedMps_ = input.speedMps;
    if (spinning_ && ((input.nowMs >= spinUntilMs_) || (speedMps_ <= (spinOnsetMps_ + (0.2F * cal::kStabilityWheelspinMps2))))) {
        spinning_ = false;
    }
}

void Stability::takeMotion(const StabilityInput& input) noexcept
{
    if (!input.motionValid || (haveMotion_ && (input.motionCounter == motionCounter_))) {
        return;
    }
    const std::array<float, 6U> raw{input.axMps2, input.ayMps2, input.azMps2, input.rollRateRadps, input.pitchRateRadps, input.yawRateRadps};
    const bool same = haveMotion_ && std::equal(raw.begin(), raw.end(), lastRaw_.begin());
    sameSamples_ = same ? (sameSamples_ + 1U) : 1U;
    const float share = haveMotion_ ? blend(sampleSeconds(input.motionTimeMs, motionTimeMs_), cal::kStabilityFilterS) : 1.0F;
    if (std::isfinite(input.axMps2) && std::isfinite(input.ayMps2) && std::isfinite(input.yawRateRadps)) {
        ax_ += share * (input.axMps2 - ax_);
        ay_ += share * (input.ayMps2 - ay_);
        yaw_ += share * (input.yawRateRadps - yaw_);
    }
    lastRaw_ = raw;
    haveMotion_ = true;
    motionCounter_ = input.motionCounter;
    motionTimeMs_ = input.motionTimeMs;
}

bool Stability::sensorFault(const StabilityInput& input) const noexcept
{
    const std::uint64_t maxAge = cal::kStabilityMotionMaxAgeMs;
    const bool oldSpeed = !input.speedValid || ((input.nowMs - input.speedAtMs) > maxAge);
    const bool oldMotion = !input.motionValid || ((input.nowMs - input.motionAtMs) > maxAge);
    const bool range = !within(input.axMps2, cal::kStabilityAccelRangeMps2) || !within(input.ayMps2, cal::kStabilityAccelRangeMps2) ||
                       !within(input.azMps2, cal::kStabilityAccelRangeMps2) || !within(input.rollRateRadps, cal::kStabilityRateRangeRadps) ||
                       !within(input.pitchRateRadps, cal::kStabilityRateRangeRadps) || !within(input.yawRateRadps, cal::kStabilityRateRangeRadps) ||
                       !within(input.frontAngleRad, 1.05F);
    const bool frozen = (sameSamples_ >= cal::kStabilityFrozenSamples) && (input.speedMps >= kStandstillMps);
    return oldSpeed || oldMotion || range || frozen;
}

/* The wheels as they will be: they follow, with the steering's response, the front angle the vehicle has applied and the rear angle sent to it so far. */
void Stability::followSteering(const StabilityInput& input, float dtS) noexcept
{
    constexpr float kMostRad = 1.05F;   // no vehicle steers further
    const float share = blend(dtS, cal::kSteeringResponseS);
    if (within(input.frontAngleRad, kMostRad)) {
        frontRad_ += share * (input.frontAngleRad - frontRad_);
    }
    rearSeenRad_ += share * (sentRearRad_ - rearSeenRad_);   // the requested angle too: the rear-steering mode's yaw is not a fault
}

Stability::Errors Stability::errors(float speedMps, float dtS) noexcept
{
    Errors error;
    const float share = blend(dtS, cal::kStabilityFilterS);   // the expectation is filtered as the measurement is
    driverYaw_ += share * ((speedMps * std::tan(frontRad_) / cal::kVehicleWheelbaseM) - driverYaw_);
    wheelsYaw_ += share * ((speedMps * (std::tan(frontRad_) - std::tan(rearSeenRad_)) / cal::kVehicleWheelbaseM) - wheelsYaw_);
    // the expected acceleration and its direction are the driver's demand alone: with the rear in it, a correction would push the expected vector under the
    // gate, lose the direction error, relax, and start again
    ayExpected_ += share * ((speedMps * speedMps * std::tan(frontRad_) / cal::kVehicleWheelbaseM) - ayExpected_);
    if (speedMps < kStandstillMps) {
        return error;
    }
    const float gripYaw = cal::kStabilityGripLatMaxMps2 / speedMps;
    error.referenceRadps = std::clamp(driverYaw_, -gripYaw, gripYaw);
    error.yawRadps = yaw_ - error.referenceRadps;
    error.disturbanceRadps = yaw_ - std::clamp(wheelsYaw_, -gripYaw, gripYaw);
    error.slipRadps = (ay_ / speedMps) - yaw_;
    const float expected = std::hypot(axExpected_, ayExpected_);
    error.vectors = expected >= cal::kStabilityAccelGateMps2;
    if (error.vectors) {
        error.ratio = std::hypot(ax_, ay_) / expected;
        error.angleRad = wrap(std::atan2(ay_, ax_) - std::atan2(ayExpected_, axExpected_));
    }
    return error;
}

/* The state of this cycle. A condition has to hold for the confirmation time to be believed, and calm for the dwell time to return to normal. */
StabilityState Stability::classify(const StabilityInput& input, const Errors& error) noexcept
{
    const float factor = input.rally ? cal::kStabilityRallyYawFactor : 1.0F;
    const float angleOn = radians(input.rally ? cal::kStabilityRallyAngleOnDeg : cal::kStabilityAngleOnDeg);
    const float angleOff = angleOn * (cal::kStabilityAngleOffDeg / cal::kStabilityAngleOnDeg);
    const float reference = std::fabs(error.referenceRadps);
    const float yawOn = factor * std::max(cal::kStabilityYawFloorRadps, cal::kStabilityYawOnFraction * reference);
    const float yawOff = factor * std::max(0.5F * cal::kStabilityYawFloorRadps, cal::kStabilityYawOffFraction * reference);
    // during a correction, only yaw on its side counts; otherwise yaw beyond the demand in a turn, and any yaw driving straight
    const bool correcting = state_ == StabilityState::Oversteer;
    float excess = std::fabs(error.disturbanceRadps);
    if (correcting) {
        excess = error.disturbanceRadps * static_cast<float>(side_);
    } else if (reference >= cal::kStabilityYawFloorRadps) {
        excess = (error.referenceRadps > 0.0F) ? error.disturbanceRadps : -error.disturbanceRadps;
    }
    const bool vectors = error.vectors && !spinning_;   // a spinning wheel makes the expected vector and the slip rate wrong
    const bool slipping = !spinning_ && (std::fabs(error.slipRadps) > (factor * cal::kStabilitySlipRateOnRadps));

    const bool over = (excess > yawOn) || slipping || (vectors && (std::fabs(error.angleRad) > angleOn));
    const bool under = vectors && (error.ratio < cal::kStabilityRatioOn) && (std::fabs(error.angleRad) <= angleOn) && (std::fabs(yaw_) < std::fabs(driverYaw_));   // against the demand, not the grip-limited reference
    const bool calmOver = (excess < yawOff) && (!vectors || (std::fabs(error.angleRad) < angleOff)) && !slipping;
    const bool calmUnder = !vectors || (error.ratio > cal::kStabilityRatioOff);

    const float dtS = static_cast<float>(input.nowMs - lastStepMs_) / 1000.0F;
    overHeldS_ = over ? (overHeldS_ + dtS) : 0.0F;
    underHeldS_ = under ? (underHeldS_ + dtS) : 0.0F;
    calmHeldS_ = (correcting ? calmOver : calmUnder) ? (calmHeldS_ + dtS) : 0.0F;

    if (correcting) {
        return (calmHeldS_ < cal::kStabilityDwellS) ? StabilityState::Oversteer : StabilityState::Normal;
    }
    if (over && ((overHeldS_ + kTimingJitterS) >= cal::kStabilityConfirmS)) {
        const float angleTerm = vectors ? error.angleRad : 0.0F;
        const float push = (cal::kStabilityKp * error.disturbanceRadps) - (cal::kStabilityKslip * error.slipRadps) - (cal::kStabilityKangle * angleTerm);
        side_ = (push >= 0.0F) ? 1 : -1;
        calmHeldS_ = 0.0F;
        return StabilityState::Oversteer;
    }
    if (under && ((underHeldS_ + kTimingJitterS) >= cal::kStabilityConfirmS)) {
        return StabilityState::Understeer;
    }
    if ((state_ == StabilityState::Understeer) && (calmHeldS_ < cal::kStabilityDwellS)) {
        return state_;
    }
    if (spinning_ || (vectors && (error.ratio > cal::kStabilityRatioHigh))) {
        return StabilityState::Implausible;
    }
    return StabilityState::Normal;
}

/* The rear angle wanted in oversteer. Rear stepping out in a left turn: yaw above the reference (positive), sideslip growing to the right and the measured
 * acceleration turned right of the expected one (both negative); the rear wheels then steer left (positive). Never to the other side than the correction
 * began on: if the sum asks for that, the wheels go straight. */
float Stability::correction(const Errors& error, float dtS) noexcept
{
    const float limit = radians(cal::kSteeringRearMaxDeg);
    const float angleTerm = error.vectors ? error.angleRad : 0.0F;
    const float integral = integral_ + (error.yawRadps * dtS);
    const float wanted = (cal::kStabilityKp * error.yawRadps) + (cal::kStabilityKi * integral) - (cal::kStabilityKslip * error.slipRadps) - (cal::kStabilityKangle * angleTerm);
    const bool otherSide = (wanted * static_cast<float>(side_)) <= 0.0F;
    const bool atLimit = !otherSide && (std::fabs(wanted) >= limit);
    const bool towardsSide = (error.yawRadps * static_cast<float>(side_)) > 0.0F;
    // the sum stops growing in the direction in which the output is already held (straight or at its limit), so it cannot wind up; it is never thrown away
    // during a correction, which would let the wheels jump out again
    if ((!otherSide && !atLimit) || (otherSide && towardsSide) || (atLimit && !towardsSide)) {
        integral_ = integral;
    }
    return otherSide ? 0.0F : std::clamp(wanted, -limit, limit);
}

bool Stability::oscillating(std::uint64_t nowMs) noexcept
{
    const int sign = (rearRad_ > kRearDeadbandRad) ? 1 : ((rearRad_ < -kRearDeadbandRad) ? -1 : 0);
    if (sign != 0) {
        if ((rearSign_ != 0) && (sign != rearSign_)) {
            reversals_[reversalCount_ % kReversals] = nowMs;
            ++reversalCount_;
        }
        rearSign_ = sign;
    }
    const std::size_t needed = cal::kStabilityOscillationReversals;
    if (reversalCount_ < needed) {
        return false;
    }
    const std::uint64_t oldest = reversals_[(reversalCount_ - needed) % kReversals];
    return (nowMs - oldest) <= milliseconds(cal::kStabilityOscillationWindowS);
}

StabilityOutput Stability::step(const StabilityInput& input) noexcept
{
    if (!started_) {
        started_ = true;
        lastStepMs_ = input.nowMs;
    }
    const float dtS = std::clamp(static_cast<float>(input.nowMs - lastStepMs_) / 1000.0F, 0.001F, 0.2F);
    takeMotion(input);
    takeSpeed(input);
    followSteering(input, dtS);
    const Errors error = errors(input.speedValid ? input.speedMps : 0.0F, dtS);

    if (sensorFault(input)) {
        faultUntilMs_ = input.nowMs + milliseconds(cal::kStabilityDwellS);
    }
    const bool standing = input.speedMps < kStandstillMps;
    const bool movingAnyway = standing && ((std::fabs(yaw_) > cal::kStabilityYawFloorRadps) || (std::hypot(ax_, ay_) > cal::kStabilityAccelGateMps2));

    StabilityState next = StabilityState::Normal;
    if (input.nowMs < faultUntilMs_) {
        next = StabilityState::SensorFault;
    } else if (input.nowMs < disabledUntilMs_) {
        next = StabilityState::Oscillating;
    } else if ((input.nowMs < lockUntilMs_) || movingAnyway) {
        next = StabilityState::Implausible;   // before the speed test: a locked wheel reads as standing still
    } else if (input.reversing || (input.speedMps < cal::kStabilityMinSpeedMps)) {
        next = StabilityState::LowSpeed;
    } else {
        next = classify(input, error);
    }
    if (next != StabilityState::Oversteer) {
        integral_ = 0.0F;
    }
    if ((next != StabilityState::Oversteer) && (next != StabilityState::Understeer)) {
        overHeldS_ = (next == StabilityState::Normal) ? overHeldS_ : 0.0F;
        underHeldS_ = (next == StabilityState::Normal) ? underHeldS_ : 0.0F;
    }
    state_ = next;

    StabilityOutput out;
    float target = 0.0F;
    float rate = cal::kStabilityRearReturnRadps;
    if (state_ == StabilityState::Oversteer) {
        target = correction(error, dtS);
        rate = cal::kStabilityRearRateRadps;
    } else if (state_ == StabilityState::Understeer) {
        const float limit = radians(cal::kStabilityUndersteerRearDeg);
        target = std::clamp(cal::kStabilityKp * error.yawRadps, -limit, limit);
        const float shortfall = std::max(0.0F, 1.0F - error.ratio);
        out.brakePct = static_cast<std::uint8_t>(std::min(cal::kStabilityBrakeGainPct * shortfall, static_cast<float>(cal::kStabilityBrakeMaxPct)));
    }
    rearRad_ = towards(rearRad_, target, rate * dtS);
    if (oscillating(input.nowMs)) {
        disabledUntilMs_ = input.nowMs + milliseconds(cal::kStabilityOscillationHoldS);
        reversalCount_ = 0U;
        rearSign_ = 0;
        state_ = StabilityState::Oscillating;
        out.brakePct = 0U;
    }
    lastStepMs_ = input.nowMs;

    out.state = state_;
    // its own angle while it corrects and until that has come back to the centre (towards() lands on 0 exactly); the requested angle otherwise
    const bool overriding = (state_ == StabilityState::Oversteer) || (state_ == StabilityState::Understeer) || (rearRad_ != 0.0F);
    if (overriding) {
        out.rearAngleRad = rearRad_;
        out.rearAngleDeciDeg = static_cast<std::int16_t>(std::lround(rearRad_ * (1800.0F / kPi)));
    } else {
        out.rearAngleRad = static_cast<float>(input.requestedRearDeciDeg) * (kPi / 1800.0F);
        out.rearAngleDeciDeg = input.requestedRearDeciDeg;
    }
    sentRearRad_ = out.rearAngleRad;
    out.unavailable = (state_ == StabilityState::SensorFault) || (state_ == StabilityState::Implausible) || (state_ == StabilityState::Oscillating);
    return out;
}

}  // namespace sdv::core
