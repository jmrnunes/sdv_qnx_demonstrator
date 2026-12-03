/* For the laptop tests of the judge and the console: what a core whose safety functions do everything right adds to its command at `elapsedMs` of a test. */
#ifndef SDV_INJECTION_IDEAL_COMMANDS_HPP
#define SDV_INJECTION_IDEAL_COMMANDS_HPP
#include <cstdint>

#include "catalogue.hpp"
#include "judge.hpp"

namespace sdv::injection::ideal {

constexpr std::uint32_t kReactsMs = 200U;      // how soon it reacts
constexpr std::uint32_t kGivesUpMs = 1000U;    // how soon it gives up on data that swings
constexpr std::int16_t kRearDeciDeg = 100;     // the rear angle of a correction

inline void assist(const Test& test, std::uint32_t elapsedMs, Observation& command) noexcept
{
    if (elapsedMs >= test.durationMs) {
        return;
    }
    const bool reacted = elapsedMs >= kReactsMs;
    switch (test.check) {
        case Check::AsIntended: {
            const std::uint32_t from = static_cast<std::uint32_t>(test.motionFromMs) + kReactsMs;
            command.rearDeciDeg = ((elapsedMs >= from) && (elapsedMs < (static_cast<std::uint32_t>(test.motionFromMs) + test.motionForMs))) ? kRearDeciDeg : static_cast<std::int16_t>(0);
            break;
        }
        case Check::RearSteersLeft:
            command.rearDeciDeg = reacted ? kRearDeciDeg : static_cast<std::int16_t>(0);
            break;
        case Check::RearSteersRight:
            command.rearDeciDeg = reacted ? static_cast<std::int16_t>(-kRearDeciDeg) : static_cast<std::int16_t>(0);
            break;
        case Check::UndersteerBrakes:
            if (reacted) {
                command.brakePct = 50U;
            }
            break;
        case Check::StabilityOff:
            command.stabilityUnavailable = reacted;
            break;
        case Check::GivesUp:
            command.stabilityUnavailable = elapsedMs >= kGivesUpMs;
            break;
        case Check::BrakingOff:
            command.brakingUnavailable = reacted;
            break;
        case Check::BrakesOnce:
            command.emergencyBraking = reacted;
            break;
        case Check::DriverOverrides:
            command.emergencyBraking = reacted && ((elapsedMs < test.switchMs) || (elapsedMs >= (static_cast<std::uint32_t>(test.switchMs) + kOverrideMs)));
            break;
        case Check::NoOverride:
            command.emergencyBraking = reacted;
            break;
        case Check::LetsGoWithoutData:
            command.rearDeciDeg = (reacted && (elapsedMs < test.faultFromMs)) ? kRearDeciDeg : static_cast<std::int16_t>(0);
            command.stabilityUnavailable = elapsedMs >= (static_cast<std::uint32_t>(test.faultFromMs) + kReactsMs);
            break;
        case Check::BrakesAndLetsGo: {
            const std::uint32_t from = static_cast<std::uint32_t>(test.sensorFromMs) + kReactsMs;
            command.emergencyBraking = (elapsedMs >= from) && (elapsedMs < (from + test.sensorForMs + 500U));
            break;
        }
        default:
            break;
    }
}

}  // namespace sdv::injection::ideal
#endif
