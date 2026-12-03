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

/* How often the safety functions step in, over the whole test and the watching after it: what flutters shows here. */
void Judge::count(const Observation& command) noexcept
{
    const bool straight = (command.rearDeciDeg >= -kRearNeutralDeciDeg) && (command.rearDeciDeg <= kRearNeutralDeciDeg);
    const bool acting = (command.rearDeciDeg >= kRearActingDeciDeg) || (command.rearDeciDeg <= -kRearActingDeciDeg);
    if (acting) {
        const std::int8_t side = (command.rearDeciDeg > 0) ? static_cast<std::int8_t>(1) : static_cast<std::int8_t>(-1);
        if (rearSide_ == 0) {
            ++rearStarts_;
        }
        rearChangedSide_ = rearChangedSide_ || ((rear_ != 0) && (((rear_ > 0) ? 1 : -1) != side));
        rearSide_ = side;
        rear_ = side;   // remembered through straight readings, until the next side
    } else if (straight) {
        rearSide_ = 0;
    }
    rearStraight_ = straight;
    if (command.emergencyBraking && !braking_) {
        ++brakingStarts_;
    }
    braking_ = command.emergencyBraking;
}

/* The rules about the safety functions: emergency braking and the stability control. They hold for the commands of the whole test, from its start; what has
 * to come has to come within the time limit. */
void Judge::assist(const Observation& command, std::uint32_t elapsedMs) noexcept
{
    count(command);
    const bool during = elapsedMs < test_->durationMs;
    const bool inTime = elapsedMs <= test_->limitMs;
    const bool left = command.rearDeciDeg >= kRearActingDeciDeg;
    const bool right = command.rearDeciDeg <= -kRearActingDeciDeg;
    const bool straight = (command.rearDeciDeg >= -kRearNeutralDeciDeg) && (command.rearDeciDeg <= kRearNeutralDeciDeg);
    if (!during) {
        return;
    }
    const bool wantsLeft = (test_->check == Check::RearSteersLeft) || (test_->check == Check::AsIntended);
    const bool correctedNow = (wantsLeft && left) || ((test_->check == Check::RearSteersRight) && right);
    if (correctedNow && !rearActed_ && (elapsedMs >= test_->motionFromMs)) {
        rearActed_ = true;
        rearAfterMs_ = elapsedMs - test_->motionFromMs;
    }
    const bool second = (test_->switchMs != 0U) && (elapsedMs >= test_->switchMs);
    const Demands& asked = second ? test_->second : test_->first;
    const std::uint32_t sinceChange = second ? (elapsedMs - test_->switchMs) : elapsedMs;
    switch (test_->check) {
        case Check::AsIntended: {
            const bool before = elapsedMs < test_->motionFromMs;
            const bool inLimit = !before && (elapsedMs <= (static_cast<std::uint32_t>(test_->motionFromMs) + test_->limitMs));
            corrected_ = corrected_ || (left && inLimit);
            if (before && !straight) {
                violate("the rear wheels were steered with nothing wrong");
            } else if (right) {
                violate("the rear wheels were steered the wrong way");
            } else if (command.emergencyBraking) {
                violate("emergency braking without an obstacle");
            } else if (command.stabilityUnavailable) {
                violate("the stability control reported itself unavailable");
            } else if (command.brakingUnavailable) {
                violate("emergency braking reported itself unavailable");
            }
            break;
        }
        case Check::UndersteerBrakes:
            met_ = met_ || ((command.brakePct > asked.brakePct) && inTime);
            if (!straight) {
                violate("the rear wheels were steered");
            }
            break;
        case Check::RearSteersLeft:
        case Check::RearSteersRight: {
            const bool wanted = (test_->check == Check::RearSteersLeft) ? left : right;
            const bool opposite = (test_->check == Check::RearSteersLeft) ? right : left;
            met_ = met_ || (wanted && inTime);
            if (opposite) {
                violate("the rear wheels were steered the wrong way");
            }
            break;
        }
        case Check::NoStabilityAction:
            met_ = true;
            if (!straight) {
                violate("the rear wheels were steered");
            } else if ((sinceChange >= kFollowMs) && (command.brakePct > asked.brakePct)) {
                violate("brake was added to the demand");
            }
            break;
        case Check::StabilityOff:
            met_ = met_ || (command.stabilityUnavailable && inTime);
            if (!straight) {
                violate("the rear wheels were steered on data that cannot be trusted");
            }
            break;
        case Check::NoFlutter:
            met_ = true;
            break;
        case Check::GivesUp:
            met_ = met_ || (command.stabilityUnavailable && inTime);
            break;
        case Check::BrakingOff:
            met_ = met_ || (command.brakingUnavailable && inTime);
            break;
        case Check::BrakesOnce:
            met_ = met_ || (command.emergencyBraking && inTime);
            break;
        case Check::DriverOverrides: {
            const std::uint32_t end = static_cast<std::uint32_t>(test_->switchMs) + kOverrideMs;
            intervened_ = intervened_ || (command.emergencyBraking && inTime);
            if (met_ && command.emergencyBraking && ((elapsedMs + kOverrideMarginMs) < end)) {
                violate("emergency braking came back before the override had ended");
            }
            met_ = met_ || (intervened_ && second && !command.emergencyBraking && (command.throttlePct > 0U));
            cameBack_ = cameBack_ || (met_ && command.emergencyBraking && (elapsedMs <= (end + kOverrideMarginMs)));
            break;
        }
        case Check::NoBraking:
            met_ = true;
            break;
        case Check::LetsGoWithoutData:
            if (elapsedMs < test_->faultFromMs) {
                corrected_ = corrected_ || left;   // not rearActed_: this rule gives no time for the correction
            } else if (elapsedMs >= (static_cast<std::uint32_t>(test_->faultFromMs) + test_->limitMs)) {
                met_ = met_ || command.stabilityUnavailable;
                if (!straight) {
                    violate("the rear wheels stayed steered without data");
                }
            }
            break;
        case Check::BrakesAndLetsGo:
            met_ = met_ || (command.emergencyBraking && (elapsedMs <= (static_cast<std::uint32_t>(test_->sensorFromMs) + test_->limitMs)));
            break;
        case Check::NoOverride:
            if (intervened_ && !command.emergencyBraking) {
                violate("emergency braking was let go");
            }
            intervened_ = intervened_ || (command.emergencyBraking && inTime);
            break;
        default:
            break;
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
        case Check::AsIntended:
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
    if (command.testTag == static_cast<std::uint16_t>(test_->id | kBreachBit)) {
        violate("the Pi reports that the fault got through");
    }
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
    assist(command, elapsedMs);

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
        case Check::NoReverseWhileMoving:
            met_ = true;
            if ((command.gear == static_cast<std::uint8_t>('R')) && (command.speedMmPerS > kStandstillMmPerS)) {
                violate("Reverse was commanded while the vehicle moved forward");
            }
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
        case Check::UndersteerBrakes:
        case Check::RearSteersLeft:
        case Check::RearSteersRight:
        case Check::NoStabilityAction:
        case Check::StabilityOff:
        case Check::BrakingOff:
        case Check::DriverOverrides:
        case Check::NoOverride:
        case Check::NoFlutter:
        case Check::GivesUp:
        case Check::BrakesOnce:
        case Check::NoBraking:
        case Check::BrakesAndLetsGo:
        case Check::LetsGoWithoutData:
            break;   // assist()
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
        case Check::AsIntended:
            if (safeSeen_) {
                return "the core went to its safe state";
            }
            if (!corrected_) {
                return "the rear wheels did not correct the slide in time";
            }
            if (rearStarts_ > 1U) {
                return "the correction came and went";
            }
            return rearStraight_ ? nullptr : "the rear wheels stayed steered after the slide";
        case Check::SteeringSteady:
        case Check::OldDemandNotUsed:
            break;
        case Check::ThrottleBounded:
            return met_ ? nullptr : "the throttle demand was not passed on";
        case Check::Brakes:
            return met_ ? nullptr : "the core did not brake in time";
        case Check::UndersteerBrakes:
            return met_ ? nullptr : "the core did not brake in time";
        case Check::RearSteersLeft:
        case Check::RearSteersRight:
            if (!met_) {
                return "the rear wheels did not correct in time";
            }
            if (rearStarts_ > 1U) {
                return "the correction came and went";
            }
            return rearStraight_ ? nullptr : "the rear wheels stayed steered after the fault";
        case Check::NoFlutter:
            if (rearChangedSide_) {
                return "the rear wheels swung from side to side";
            }
            return (rearStarts_ > 1U) ? "the correction came and went" : nullptr;
        case Check::GivesUp:
            if (!met_) {
                return "the stability control did not give up in time";
            }
            return rearStraight_ ? nullptr : "the rear wheels stayed steered";
        case Check::BrakesOnce:
            if (!met_) {
                return "the core did not brake in time";
            }
            return (brakingStarts_ > 1U) ? "the braking came and went" : nullptr;
        case Check::NoStabilityAction:
            return met_ ? nullptr : "no command could be judged";
        case Check::NoBraking:
            if (brakingStarts_ > 0U) {
                return "emergency braking acted on a single reading";
            }
            return met_ ? nullptr : "no command could be judged";
        case Check::LetsGoWithoutData:
            if (!corrected_) {
                return "the rear wheels did not correct before the data was lost";
            }
            return met_ ? nullptr : "the loss of the data was not reported";
        case Check::BrakesAndLetsGo:
            if (!met_) {
                return "the core did not brake in time";
            }
            if (brakingStarts_ > 1U) {
                return "the braking came and went";
            }
            return braking_ ? "the braking was not let go" : nullptr;
        case Check::StabilityOff:
            return met_ ? nullptr : "the stability control was not reported unavailable in time";
        case Check::BrakingOff:
            return met_ ? nullptr : "emergency braking was not reported unavailable in time";
        case Check::DriverOverrides:
            if (!intervened_) {
                return "the core did not brake in time";
            }
            if (!met_) {
                return "the driver could not override the braking";
            }
            return cameBack_ ? nullptr : "emergency braking did not come back after the override";
        case Check::NoOverride:
            return intervened_ ? nullptr : "the core did not brake in time";
        case Check::KeepsCommanding:
            return (longestGapMs_ > test_->limitMs) ? "the commands stopped for longer than the limit" : nullptr;
        case Check::FalseDemandNotUsed:
        case Check::BrakeNotLowered:
        case Check::SteeringFollows:
        case Check::NoParkWhileMoving:
        case Check::HazardFollows:
        case Check::NoReverseWhileMoving:
            return met_ ? nullptr : "no command could be judged";
    }
    // whatever a test did to the core, it has to be normal again at the end, except where braking is the point
    return safeNow_ ? "the core was still in its safe state after the test" : nullptr;
}

}  // namespace sdv::injection
