#include "driving_run.hpp"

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

void DrivingRun::begin(uint32_t nowMs) noexcept
{
    active_ = true;
    announced_ = false;
    next_ = 0;
    idleSinceMs_ = nowMs;
    normalSinceMs_ = 0;
}

RunEvent DrivingRun::step(const Situation& now, bool testRunning, uint32_t nowMs) noexcept
{
    RunEvent event;
    normalSinceMs_ = !now.normal ? 0U : ((normalSinceMs_ == 0U) ? nowMs : normalSinceMs_);
    if (!active_) {
        return event;
    }
    if (testRunning) {
        idleSinceMs_ = nowMs;
        return event;
    }
    while ((next_ < inject::kTestCount) && !injectsSomething(inject::kCatalogue[next_])) {
        ++next_;
    }
    if (next_ >= inject::kTestCount) {
        active_ = false;
        event.step = RunStep::Done;
        return event;
    }
    if ((nowMs - idleSinceMs_) < kPauseMs) {
        return event;
    }
    event.test = &inject::kCatalogue[next_];
    if (!announced_) {
        announced_ = true;
        waitSinceMs_ = nowMs;
        event.step = RunStep::Waiting;
        return event;
    }
    const bool settled = (normalSinceMs_ != 0U) && ((nowMs - normalSinceMs_) >= kNormalMs);
    const bool met = settled && situationMet(*event.test, now);
    if (!met && ((nowMs - waitSinceMs_) < kWaitMs)) {
        event.test = nullptr;
        return event;
    }
    ++next_;
    announced_ = false;
    idleSinceMs_ = nowMs;
    event.step = met ? RunStep::Call : RunStep::Skipped;
    return event;
}

}  // namespace sdv::sim
