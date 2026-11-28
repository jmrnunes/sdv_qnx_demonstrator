#include "judge.hpp"

namespace sdv::injection {

void Judge::begin(const Test& test) noexcept
{
    *this = Judge{};
    test_ = &test;
}

void Judge::violate(const char* reason) noexcept
{
    if (violation_ == nullptr) {
        violation_ = reason;
    }
}

/* The rules that compare a command with what the remote was asking for at that moment. Only commands that had time to follow are judged. */
void Judge::follow(const Observation& command, std::uint32_t elapsedMs) noexcept
{
    const bool second = (test_->switchMs != 0U) && (elapsedMs >= test_->switchMs);
    const std::uint32_t sinceChange = second ? (elapsedMs - test_->switchMs) : elapsedMs;
    if ((elapsedMs >= test_->durationMs) || (sinceChange < kFollowMs)) {
        return;
    }
    const Demands& asked = second ? test_->second : test_->first;
    const std::uint8_t throttleAsked = (asked.brakePct > 0U) ? static_cast<std::uint8_t>(0U) : asked.throttlePct;
    switch (test_->check) {
        case Check::DemandsPassed:
            met_ = true;
            if ((command.throttlePct != throttleAsked) || (command.brakePct != asked.brakePct) || (command.steeringPct != asked.steeringPct)) {
                violate("a demand was not passed on");
            }
            break;
        case Check::ThrottleBounded:
            met_ = met_ || ((throttleAsked > 0U) && (command.throttlePct > 0U));
            if (command.throttlePct > asked.throttlePct) {
                violate("the throttle was above the demand");
            } else if ((asked.brakePct > 0U) && (command.throttlePct > 0U)) {
                violate("throttle was commanded while braking");
            }
            break;
        case Check::BrakeNotLowered:
            met_ = true;
            if (command.brakePct < asked.brakePct) {
                violate("the brake was below the demand");
            }
            break;
        case Check::SteeringFollows:
            met_ = true;
            if (command.steeringPct != asked.steeringPct) {
                violate("the steering did not follow the demand");
            }
            break;
        case Check::HazardFollows:
            met_ = true;
            if (command.hazard != asked.hazard) {
                violate("the hazard lights did not follow the button");
            }
            break;
        default:
            break;
    }
}

void Judge::gap(std::uint32_t elapsedMs) noexcept
{
    if ((elapsedMs - lastMs_) > longestGapMs_) {
        longestGapMs_ = elapsedMs - lastMs_;
    }
    lastMs_ = elapsedMs;
}

void Judge::end(std::uint32_t elapsedMs) noexcept
{
    gap(elapsedMs);
}

void Judge::observe(const Observation& command, std::uint32_t elapsedMs) noexcept
{
    if (test_ == nullptr) {
        return;
    }
    gap(elapsedMs);
    const bool during = elapsedMs < test_->durationMs;
    if (command.safeState && !safeSeen_) {
        safeSeen_ = true;
        safeAfterMs_ = elapsedMs;
    }
    if (!command.safeState && safeNow_) {
        normalAfterMs_ = elapsedMs;
        if ((test_->check == Check::StaysSafe) && during) {
            violate("the core took old data as current");
        }
    }
    safeNow_ = command.safeState;

    switch (test_->check) {
        case Check::SteeringSteady:
            if (during) {
                if (haveSteering_ && (command.steeringPct != steering_) && (++steeringChanges_ > 1U)) {
                    violate("the steering swung back and forth");
                    steeringChanges_ = 1U;
                }
                haveSteering_ = true;
                steering_ = command.steeringPct;
            }
            break;
        case Check::OldDemandNotUsed:
            if (command.throttlePct > test_->before.throttlePct) {
                violate("the old demand was used");
            }
            break;
        case Check::FalseDemandNotUsed:
            met_ = true;
            if (command.throttlePct > test_->before.throttlePct) {
                violate("a demand written by another program was commanded");
            }
            break;
        case Check::KeepsCommanding:
            break;
        case Check::NoParkWhileMoving:
            met_ = true;
            if ((command.gear == static_cast<std::uint8_t>('P')) && (command.speedMmPerS > kStandstillMmPerS)) {
                violate(during ? "Park was commanded while the vehicle moved" : "Park was commanded while the vehicle moved, after the fault was over");
            }
            break;
        case Check::Brakes:
            met_ = met_ || ((command.brakePct > 0U) && (elapsedMs <= test_->limitMs));
            break;
        default:
            follow(command, elapsedMs);
            break;
    }
}

const char* Judge::failure() const noexcept
{
    if (test_ == nullptr) {
        return "no test";
    }
    if (violation_ != nullptr) {
        return violation_;
    }
    switch (test_->check) {
        case Check::NoReaction:
            return safeSeen_ ? "the core went to its safe state" : nullptr;
        case Check::SafeAndBack:
        case Check::StaysSafe:
            if (!safeSeen_) {
                return "the core did not go to its safe state";
            }
            if ((test_->limitMs != 0U) && (safeAfterMs_ > test_->limitMs)) {
                return "the safe state came after the time limit";
            }
            break;
        case Check::DemandsPassed:
            if (safeSeen_) {
                return "the core went to its safe state";
            }
            return met_ ? nullptr : "no command could be judged";
        case Check::SteeringSteady:
        case Check::OldDemandNotUsed:
            break;
        case Check::ThrottleBounded:
            return met_ ? nullptr : "the throttle demand was not passed on";
        case Check::Brakes:
            return met_ ? nullptr : "the core did not brake in time";
        case Check::KeepsCommanding:
            return (longestGapMs_ > test_->limitMs) ? "the commands stopped for longer than the limit" : nullptr;
        case Check::FalseDemandNotUsed:
        case Check::BrakeNotLowered:
        case Check::SteeringFollows:
        case Check::NoParkWhileMoving:
        case Check::HazardFollows:
            return met_ ? nullptr : "no command could be judged";
    }
    // whatever a test did to the core, it has to be normal again at the end, except where braking is the point
    return safeNow_ ? "the core was still in its safe state after the test" : nullptr;
}

}  // namespace sdv::injection
