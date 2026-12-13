#include "driving_run.hpp"

#include <array>

#include "inject_station.hpp"

namespace sdv::sim {

namespace inject = sdv::injection;

bool injectsSomething(const inject::Test& test) noexcept
{
    return (test.fault != inject::Fault::None) || (test.sensor != inject::Sensor::AsModelled) || (test.motion != inject::Motion::AsModelled) || (test.piFault != inject::PiFault::None);
}

bool situationMet(const inject::Test& test, const Situation& now) noexcept
{
    const inject::Demands& from = test.before;
    const bool moving = test.needsMotion || (test.minSpeedMmPerS != 0U);
    if (moving) {
        const uint16_t least = (test.minSpeedMmPerS > DrivingRun::kMovingMmPerS) ? test.minSpeedMmPerS : DrivingRun::kMovingMmPerS;
        if ((now.speedMmPerS < least) || (now.gear != static_cast<char>(from.gear))) {
            return false;
        }
    } else if ((from.gear == 'R') && (now.gear != 'R')) {
        return false;
    }
    if (from.steeringPct != 0) {   // a turn the same way, at least half as tight
        const int share = (static_cast<int>(now.steeringPct) * 2) / static_cast<int>(from.steeringPct);
        if (share < 1) {
            return false;
        }
    }
    return (test.group != inject::Group::Stability) || (now.rally == from.rally);
}

namespace {

bool disturbsTheGuest(const inject::Test& test) noexcept
{
    return (test.piFault == inject::PiFault::KillGuest) || (test.piFault == inject::PiFault::FreezeGuest) || (test.piFault == inject::PiFault::HangGuest) ||
           (test.piFault == inject::PiFault::BusyGuest);
}

bool inStress(const inject::Test& test, uint8_t phase, RunKind kind) noexcept
{
    if (!injectsSomething(test) || disturbsTheGuest(test)) {
        return false;
    }
    if (kind == RunKind::StressPartner) {   // the remote's own, beside the vehicle's
        return (test.fault != inject::Fault::None) && (test.target == inject::Target::Remote) && !hasVehiclePart(test);
    }
    return (phase < 3U) || (hasVehiclePart(test) && !hasRemotePart(test));
}

}  // namespace

bool inVehicleAloneRun(const inject::Test& test) noexcept
{
    return injectsSomething(test) && !hasRemotePart(test) && !disturbsTheGuest(test);
}

void DrivingRun::begin(uint32_t nowMs, RunKind kind, uint32_t seed) noexcept
{
    active_ = true;
    announced_ = false;
    next_ = 0;
    idleSinceMs_ = nowMs;
    normalSinceMs_ = 0;
    beganMs_ = nowMs;
    kind_ = kind;
    random_ = (seed != 0U) ? seed : 1U;
    chosen_ = nullptr;
}

uint8_t DrivingRun::phase(uint32_t nowMs) const noexcept
{
    const uint32_t n = (nowMs - beganMs_) / kPhaseMs;
    return static_cast<uint8_t>((n >= 2U) ? 3U : (n + 1U));
}

/* The next test of the run, null when there is none left (a sequence) or none to take (the vehicle alone). */
const inject::Test* DrivingRun::choose(uint32_t nowMs) noexcept
{
    if (kind_ == RunKind::VehicleAlone) {   // round and round: after the last, the first again
        for (size_t tried = 0; tried < inject::kTestCount; ++tried) {
            const inject::Test& test = inject::kCatalogue[next_];
            next_ = (next_ + 1U) % inject::kTestCount;
            if (inVehicleAloneRun(test)) {
                return &test;
            }
        }
        return nullptr;
    }
    if (kind_ == RunKind::Sequence) {
        while ((next_ < inject::kTestCount) && !injectsSomething(inject::kCatalogue[next_])) {
            ++next_;
        }
        return (next_ < inject::kTestCount) ? &inject::kCatalogue[next_++] : nullptr;
    }
    std::array<const inject::Test*, inject::kTestCount> pool{};
    size_t count = 0;
    for (const inject::Test& test : inject::kCatalogue) {
        if (inStress(test, phase(nowMs), kind_)) {
            pool[count++] = &test;
        }
    }
    random_ ^= random_ << 13;   // xorshift
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    return (count != 0U) ? pool[random_ % count] : nullptr;
}

RunEvent DrivingRun::step(const Situation& now, bool testRunning, uint32_t nowMs) noexcept
{
    RunEvent event;
    normalSinceMs_ = !now.normal ? 0U : ((normalSinceMs_ == 0U) ? nowMs : normalSinceMs_);
    if (!active_) {
        return event;
    }
    const bool stress = (kind_ == RunKind::Stress) || (kind_ == RunKind::StressPartner);
    if (stress && ((nowMs - beganMs_) >= (3U * kPhaseMs))) {
        active_ = false;
        event.step = RunStep::Done;
        return event;
    }
    if ((kind_ == RunKind::StressPartner) && (phase(nowMs) < 3U)) {
        idleSinceMs_ = nowMs;
        return event;
    }
    if (testRunning) {
        idleSinceMs_ = nowMs;
        return event;
    }
    const uint32_t pause = !stress ? kPauseMs : ((phase(nowMs) == 1U) ? kPauseMs : ((phase(nowMs) == 2U) ? kClosePauseMs : kPairPauseMs));
    if ((nowMs - idleSinceMs_) < pause) {
        return event;
    }
    if (!announced_) {
        chosen_ = choose(nowMs);
        if (chosen_ == nullptr) {
            active_ = false;
            event.step = RunStep::Done;
            return event;
        }
        announced_ = true;
        waitSinceMs_ = nowMs;
        event.step = RunStep::Waiting;
        event.test = chosen_;
        return event;
    }
    // the first two phases of a stress run wait for the core to be normal again, as a sequence does; two at once do not
    const bool settled = (stress && (phase(nowMs) == 3U)) || ((normalSinceMs_ != 0U) && ((nowMs - normalSinceMs_) >= (stress ? pause : kNormalMs)));
    const bool met = settled && situationMet(*chosen_, now);
    if (!met && ((nowMs - waitSinceMs_) < (stress ? kStressWaitMs : kWaitMs))) {
        return event;
    }
    announced_ = false;
    idleSinceMs_ = nowMs;
    event.step = met ? RunStep::Call : RunStep::Skipped;
    event.test = chosen_;
    return event;
}

}  // namespace sdv::sim
