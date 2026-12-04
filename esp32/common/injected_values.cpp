#include "injected_values.hpp"

#include <cmath>

#include "calibration_values.hpp"

namespace sdv::sim {

namespace {

constexpr float kRadPerDegree = 0.01745329F;
constexpr float kOutOfRangeMps2 = 200.0F;
constexpr float kVibrationMps2 = 3.0F;
constexpr float kVibrationRadps = 0.05F;

/* Turns the horizontal acceleration by `angle`, positive to the left. */
void rotate(Motion& motion, float angle)
{
    const float ax = motion.axMps2;
    motion.axMps2 = (ax * std::cos(angle)) - (motion.ayMps2 * std::sin(angle));
    motion.ayMps2 = (ax * std::sin(angle)) + (motion.ayMps2 * std::cos(angle));
}

}  // namespace

/* What the motion sensor reports during a test, given what it would read (`motion`, from the wheels as they are, so the core's corrections have their effect)
 * and last read outside a fault (`healthy`). `frontRad` says which way the vehicle is turning. */
void disturbMotion(const sdv::injection::Inputs& inputs, const Motion& healthy, float frontRad, uint32_t reading, Motion& motion)
{
    namespace inject = sdv::injection;
    const float turn = (frontRad >= 0.0F) ? 1.0F : -1.0F;   // 1: a left turn
    const float swing = ((reading % 2U) == 0U) ? 1.0F : -1.0F;
    const float floorRadps = sdv::calibration::kStabilityYawFloorRadps;
    switch (inputs.motion) {
        case inject::Motion::Understeer:
            motion.axMps2 *= inject::kUndersteerShare;
            motion.ayMps2 *= inject::kUndersteerShare;
            motion.yawRateRadps *= inject::kUndersteerShare;
            break;
        case inject::Motion::Oversteer: {
            const float share = (inputs.elapsedMs >= inject::kOversteerRampMs) ? 1.0F : static_cast<float>(inputs.elapsedMs) / static_cast<float>(inject::kOversteerRampMs);
            rotate(motion, -turn * share * inject::kOversteerAngleDeg * kRadPerDegree);   // out of a left turn is to the right
            motion.yawRateRadps += turn * share * inject::kOversteerYawRadps;
            break;
        }
        case inject::Motion::YawDisturbance:
            motion.yawRateRadps += inject::kYawDisturbanceRadps;
            break;
        case inject::Motion::YawPulses:
            motion.yawRateRadps += inputs.secondPulse ? 0.0F : inject::kYawDisturbanceRadps;
            break;
        case inject::Motion::YawHovering:
            motion.yawRateRadps += floorRadps * (inputs.secondPulse ? inject::kHoverLow : inject::kHoverHigh);
            break;
        case inject::Motion::YawSwinging:
            motion.yawRateRadps += inputs.secondPulse ? -inject::kYawDisturbanceRadps : inject::kYawDisturbanceRadps;
            break;
        case inject::Motion::SteadySlide:
            rotate(motion, -turn * inject::kSlideAngleDeg * kRadPerDegree);
            break;
        case inject::Motion::Frozen:
            motion = healthy;
            break;
        case inject::Motion::OutOfRange:
            motion.ayMps2 = kOutOfRangeMps2;
            break;
        case inject::Motion::Noisy:
            motion.axMps2 += swing * kVibrationMps2;
            motion.ayMps2 -= swing * kVibrationMps2;
            motion.yawRateRadps += swing * kVibrationRadps;
            break;
        case inject::Motion::NoSteeringAngle:
            motion.validity = static_cast<uint8_t>(motion.validity & ~kMotionSteeringValid);
            break;
        case inject::Motion::AsModelled:
        case inject::Motion::WheelLock:
        case inject::Motion::WheelSpin:
            break;
    }
}

/* What the vehicle state reports during a test: the corners, and the speed if the test makes it wrong (the layout is in sim_signals.hpp). `reading` counts the
 * vehicle's periods, for what is wrong in single frames. */
void reportFaults(const sdv::injection::Inputs& inputs, uint32_t reading, bool measured, sdv::link::Frame& state)
{
    namespace inject = sdv::injection;
    for (size_t corner = 0; corner < 4U; ++corner) {
        const bool rear = corner >= 2U;
        const bool flicker = !rear && (inputs.sensor == inject::Sensor::ObstacleFlicker) && !inputs.secondPulse;
        const bool blip = !rear && (inputs.sensor == inject::Sensor::ObstacleBlips) && ((reading % inject::kBlipEveryFrames) == 0U);
        const bool obstacle = (inputs.sensor == inject::Sensor::ObstacleClose) || flicker || blip || (rear && (inputs.sensor == inject::Sensor::ObstacleBehind));
        if (obstacle || !measured) {   // a measuring vehicle keeps what its sensors read where the test puts nothing
            sdv::link::putLe16(state.payload.data() + (2U * corner), obstacle ? inject::kObstacleMm : kNothingThereMm);
        }
    }
    if ((inputs.sensor == inject::Sensor::SpeedStuckAtZero) || (inputs.motion == inject::Motion::WheelLock)) {
        sdv::link::putLe16(state.payload.data() + 8, 0U);
    } else if (inputs.motion == inject::Motion::WheelSpin) {
        const uint32_t speed = sdv::link::getLe16(state.payload.data() + 8);
        const uint32_t spun = speed + (speed / 2U);
        sdv::link::putLe16(state.payload.data() + 8, static_cast<uint16_t>(spun > 0xFFFFU ? 0xFFFFU : spun));
    }
    if (inputs.sensor == inject::Sensor::DistancesInvalid) {
        state.payload[10] = 0U;
    }
}

}  // namespace sdv::sim
