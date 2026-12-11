/* See cruise.hpp. */
#include "cruise.hpp"

#include <algorithm>

#include "calibration_values.hpp"

namespace sdv::core {

namespace {

namespace cal = sdv::calibration;

constexpr std::uint8_t kBrakeTouchPct = 3U;       // a brake demand above this is the driver braking
constexpr float kBelowRangeKmh = 5.0F;            // this far under the range, cruise control ends
constexpr float kNotHeldShare = 0.7F;             // below this share of the speed aimed at ...
constexpr std::uint64_t kNotHeldMs = 8000U;       // ... for this long, it cannot be held
constexpr std::uint64_t kSampleApartMs = 100U;
constexpr std::uint64_t kWindowMs = 1000U;        // the closing speed is taken over at least this long
constexpr float kJumpM = 3.0F;                    // between two samples: another obstacle
constexpr float kOpeningMps = 0.3F;               // an obstacle drawing away faster than this is no longer followed
constexpr float kClimbBackFactor = 2.0F;          // the speed comes back this many times faster than it sagged

float seconds(std::uint64_t ms) noexcept { return static_cast<float>(ms) / 1000.0F; }

std::uint64_t milliseconds(float s) noexcept { return static_cast<std::uint64_t>(s * 1000.0F); }

float towards(float value, float target, float step) noexcept
{
    return (value < target) ? std::min(value + step, target) : std::max(value - step, target);
}

std::uint8_t rounded(float value) noexcept { return static_cast<std::uint8_t>(std::min(std::max(value, 0.0F), 255.0F) + 0.5F); }

}  // namespace

void Cruise::propose(CruiseAsk what, std::uint8_t kmh) noexcept
{
    asked_ = true;
    what_ = what;
    kmh_ = kmh;
}

CruiseEnd Cruise::obstacle(const CruiseInput& input) const noexcept
{
    if (!input.dataCurrent) {
        return CruiseEnd::DataLost;
    }
    if (input.driverBrakePct > kBrakeTouchPct) {
        return CruiseEnd::Brake;
    }
    if (input.gear != 'D') {
        return CruiseEnd::Gear;
    }
    if (input.emergency) {
        return CruiseEnd::Braking;
    }
    if (input.stabilityActing) {
        return CruiseEnd::Stability;
    }
    return input.blind ? CruiseEnd::Blind : CruiseEnd::None;
}

void Cruise::end(CruiseEnd why) noexcept
{
    report_ = CruiseReport{0U, 0U, 0U, 0U, why, static_cast<std::uint8_t>(report_.events + 1U), {}};
}

void Cruise::refuse(CruiseEnd why) noexcept
{
    report_.why = why;
    report_.events = static_cast<std::uint8_t>(report_.events + 1U);
}

void Cruise::engage(const CruiseInput& input) noexcept
{
    CruiseEnd why = obstacle(input);
    const float rounded_ = static_cast<float>(rounded(input.speedKmh));
    if ((why == CruiseEnd::None) && (rounded_ < static_cast<float>(cal::kCruiseMinKmh))) {
        why = CruiseEnd::TooSlow;
    }
    if ((why == CruiseEnd::None) && (rounded_ > static_cast<float>(cal::kCruiseMaxKmh))) {
        why = CruiseEnd::TooFast;
    }
    if (why != CruiseEnd::None) {
        refuse(why);
        return;
    }
    report_ = CruiseReport{1U, rounded(input.speedKmh), rounded(input.speedKmh), 0U, CruiseEnd::None, report_.events, {}};
    aimKmh_ = rounded_;
    integralPct_ = std::min(rounded_ * cal::kCruiseThrottlePerKmh, static_cast<float>(kMaxThrottlePct));
    throttlePct_ = integralPct_;
    slowSinceMs_ = 0U;
    samples_ = 0U;
    closingSinceMs_ = 0U;
    followKmh_ = 0.0F;
    upSinceMs_ = 0U;
    downSinceMs_ = 0U;
    climbPct_ = 0.0F;
}

void Cruise::serve(const CruiseInput& input) noexcept
{
    if (!asked_) {
        return;
    }
    asked_ = false;
    const bool on = report_.active != 0U;
    if (what_ == CruiseAsk::Off) {
        if (on) {
            end(CruiseEnd::Request);
        }
    } else if (what_ == CruiseAsk::On) {
        if (!on) {
            engage(input);
        }
    } else if (on && (what_ == CruiseAsk::Speed)) {
        const int change = static_cast<int>(kmh_) - static_cast<int>(report_.setKmh);
        if ((kmh_ >= cal::kCruiseMinKmh) && (kmh_ <= cal::kCruiseMaxKmh) && (static_cast<std::uint32_t>((change < 0) ? -change : change) <= cal::kCruiseSuggestMaxKmh)) {
            report_.setKmh = kmh_;
            followKmh_ = 0.0F;
        } else {
            refuse(CruiseEnd::Proposal);
        }
    } else {
        // a speed proposed while not engaged, or a value the request does not define: nothing
    }
}

/* The speed at which the obstacle ahead comes closer, over the last second or so; `known` is false until there is that much of the same obstacle. */
float Cruise::closingMps(const CruiseInput& input, bool& known) noexcept
{
    known = false;
    if (input.aheadM > cal::kCruiseFollowRangeM) {
        samples_ = 0U;
        return 0.0F;
    }
    const bool fresh = (samples_ == 0U) || ((input.distanceCounter != distanceCounter_) && ((input.nowMs - history_[(samples_ - 1U) % kHistory].atMs) >= kSampleApartMs));
    if (fresh) {
        if ((samples_ > 0U) && (std::max(input.aheadM - history_[(samples_ - 1U) % kHistory].m, history_[(samples_ - 1U) % kHistory].m - input.aheadM) > kJumpM)) {
            samples_ = 0U;
        }
        history_[samples_ % kHistory] = Sample{input.nowMs, input.aheadM};
        ++samples_;
        distanceCounter_ = input.distanceCounter;
    }
    const Sample& newest = history_[(samples_ - 1U) % kHistory];
    const std::size_t held = std::min(samples_, kHistory);
    for (std::size_t back = 1U; back < held; ++back) {   // the youngest sample old enough
        const Sample& old = history_[(samples_ - 1U - back) % kHistory];
        if ((newest.atMs - old.atMs) >= kWindowMs) {
            known = true;
            return (old.m - newest.m) / seconds(newest.atMs - old.atMs);
        }
    }
    return 0.0F;
}

void Cruise::follow(const CruiseInput& input) noexcept
{
    bool known = false;
    const float closing = closingMps(input, known);
    const float ownMps = input.speedKmh / 3.6F;
    const float set = static_cast<float>(report_.setKmh);
    const float lowest = set * (1.0F - (static_cast<float>(cal::kCruiseReduceMaxPct) / 100.0F));
    const bool nearing = known && (closing >= (ownMps * cal::kCruiseFollowClosingPct / 100.0F));
    closingSinceMs_ = nearing ? ((closingSinceMs_ == 0U) ? input.nowMs : closingSinceMs_) : 0U;
    if (nearing && ((followKmh_ > 0.0F) || ((input.nowMs - closingSinceMs_) >= milliseconds(cal::kCruiseFollowConfirmS)))) {
        const float theirs = std::max((ownMps - closing) * 3.6F, lowest);
        followKmh_ = (followKmh_ > 0.0F) ? std::min(followKmh_, theirs) : std::min(theirs, set);
        followedMs_ = input.nowMs;
    } else if (known && (closing > -kOpeningMps) && (followKmh_ > 0.0F)) {
        followedMs_ = input.nowMs;   // as far away as before: still behind it
    } else if ((followKmh_ > 0.0F) && ((input.nowMs - followedMs_) > milliseconds(cal::kCruiseFollowReleaseS))) {
        followKmh_ = 0.0F;
    } else {
        // nothing new
    }
}

void Cruise::slope(const CruiseInput& input, float s) noexcept
{
    const bool up = input.pitchValid && (input.pitchDeg >= cal::kCruiseSlopeDeg);
    const bool down = input.pitchValid && (input.pitchDeg <= -cal::kCruiseSlopeDeg);
    upSinceMs_ = up ? ((upSinceMs_ == 0U) ? input.nowMs : upSinceMs_) : 0U;
    downSinceMs_ = down ? ((downSinceMs_ == 0U) ? input.nowMs : downSinceMs_) : 0U;
    const std::uint64_t confirm = milliseconds(cal::kCruiseSlopeConfirmS);
    const bool climbing = up && ((input.nowMs - upSinceMs_) >= confirm);
    const bool falling = down && ((input.nowMs - downSinceMs_) >= confirm);
    const float most = static_cast<float>(cal::kCruiseReduceMaxPct);
    climbPct_ = towards(climbPct_, climbing ? most : 0.0F, cal::kCruiseClimbRatePctPerS * s * (climbing ? 1.0F : kClimbBackFactor));
    report_.flags = static_cast<std::uint8_t>((climbing ? kCruiseClimbing : 0U) | (falling ? kCruiseCharging : 0U));
}

std::uint8_t Cruise::step(const CruiseInput& input) noexcept
{
    const float s = (lastMs_ == 0U) ? 0.0F : std::min(seconds(input.nowMs - lastMs_), 0.1F);
    lastMs_ = input.nowMs;
    serve(input);
    if (report_.active == 0U) {
        return 0U;
    }
    CruiseEnd why = obstacle(input);
    if ((why == CruiseEnd::None) && (input.speedKmh < (static_cast<float>(cal::kCruiseMinKmh) - kBelowRangeKmh))) {
        why = CruiseEnd::TooSlow;
    }
    const bool slow = input.speedKmh < (aimKmh_ * kNotHeldShare);
    slowSinceMs_ = slow ? ((slowSinceMs_ == 0U) ? input.nowMs : slowSinceMs_) : 0U;
    if ((why == CruiseEnd::None) && slow && ((input.nowMs - slowSinceMs_) >= kNotHeldMs)) {
        why = CruiseEnd::NotHeld;
    }
    if (why != CruiseEnd::None) {
        end(why);
        return 0U;
    }

    slope(input, s);
    follow(input);
    const float set = static_cast<float>(report_.setKmh);
    float wanted = set * (1.0F - (climbPct_ / 100.0F));
    if (followKmh_ > 0.0F) {
        wanted = std::min(wanted, followKmh_);
        report_.flags = static_cast<std::uint8_t>(report_.flags | kCruiseFollowing);
    }
    aimKmh_ = towards(aimKmh_, wanted, cal::kCruiseTargetRateKmhps * s);
    report_.targetKmh = rounded(aimKmh_);

    const float error = aimKmh_ - input.speedKmh;
    const float limit = static_cast<float>(kMaxThrottlePct);
    const bool overridden = static_cast<float>(input.driverThrottlePct) > throttlePct_;
    if (!overridden) {   // while the driver asks for more, the speed above the aim says nothing about the throttle that holds it
        integralPct_ = std::min(std::max(integralPct_ + (cal::kCruiseKi * error * s), 0.0F), limit);
    }
    const float demand = std::min(std::max(integralPct_ + (cal::kCruiseKp * error), 0.0F), limit);
    throttlePct_ = std::min(demand, throttlePct_ + (cal::kCruiseRisePctPerS * s));
    return rounded(throttlePct_);
}

void CruiseControl::apply(const Region& region, std::uint64_t nowMs, CommandMode mode, const AssistReport& assist, DriveCommand& command) noexcept
{
    VehicleState vehicle;
    DriveState drive;
    RemoteDemands remote;
    MotionState motion;
    std::uint64_t vehicleAtMs = 0U;
    std::uint64_t driveAtMs = 0U;
    std::uint64_t remoteAtMs = 0U;
    std::uint64_t motionAtMs = 0U;
    const bool haveVehicle = readConsistent(region.vehicle, vehicle, vehicleAtMs) && ((vehicle.flags & 0x01U) != 0U) && ((nowMs - vehicleAtMs) <= kStaleAfterMs);
    const bool haveDrive = readConsistent(region.drive, drive, driveAtMs) && ((nowMs - driveAtMs) <= kStaleAfterMs);
    const bool haveRemote = readConsistent(region.remote, remote, remoteAtMs) && ((nowMs - remoteAtMs) <= kStaleAfterMs);
    const bool haveMotion = readConsistent(region.motion, motion, motionAtMs) && ((nowMs - motionAtMs) <= kStaleAfterMs);

    CruiseInput in;
    in.nowMs = nowMs;
    in.dataCurrent = (mode == CommandMode::Normal) && haveVehicle && haveDrive && haveRemote;
    in.speedKmh = speed_.step(haveVehicle, static_cast<float>(vehicle.speedMmPerS) / 1000.0F, vehicle.timestampMs, nowMs) * 3.6F;
    in.gear = (command.gear == drive.gear) ? drive.gear : static_cast<std::uint8_t>(0U);
    in.driverBrakePct = remote.brakePct;
    in.driverThrottlePct = remote.throttlePct;
    in.emergency = (assist.emergencyBraking != 0U) || (assist.emergencyWarning != 0U);
    in.blind = assist.emergencyUnavailable != 0U;
    in.stabilityActing = assist.stabilityActing != 0U;
    in.distanceCounter = vehicle.counter;
    in.aheadM = static_cast<float>(std::min(vehicle.cornerMm[0], vehicle.cornerMm[1])) / 1000.0F;
    in.pitchValid = haveMotion && ((motion.validity & kMotionAccelValid) != 0U);
    in.pitchDeg = static_cast<float>(motion.pitchDeciDeg) / 10.0F;

    const std::uint8_t throttle = cruise_.step(in);
    if ((cruise_.report().active != 0U) && (command.brakePct == 0U)) {
        command.throttlePct = std::max(command.throttlePct, std::min(throttle, kMaxThrottlePct));
    }
}

bool CruiseProposals::take(std::uint32_t word, CruiseAsk& what, std::uint8_t& kmh) noexcept
{
    if (first_) {
        first_ = false;
        seen_ = word;
        return false;
    }
    if (word == seen_) {
        return false;
    }
    seen_ = word;
    const std::uint32_t asked = (word >> 8U) & 0xFFU;
    if ((word == 0U) || (asked > static_cast<std::uint32_t>(CruiseAsk::Speed))) {
        return false;
    }
    what = static_cast<CruiseAsk>(asked);
    kmh = static_cast<std::uint8_t>(word & 0xFFU);
    return true;
}

}  // namespace sdv::core
