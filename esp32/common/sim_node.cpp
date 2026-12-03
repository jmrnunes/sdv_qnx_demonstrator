#include "sim_node.hpp"

#include <cmath>

#include "calibration_values.hpp"

namespace sdv::sim {

namespace {

constexpr uint16_t kClearMm = kNothingThereMm;   // the corner distances of a test without an obstacle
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

/* What the motion sensor reports during a test, given what it would read (`motion`, from the wheels as they are, so the core's corrections have their effect)
 * and last read outside a fault (`healthy`). `frontRad` says which way the vehicle is turning. */
void disturb(const sdv::injection::Inputs& inputs, const Motion& healthy, float frontRad, uint32_t reading, Motion& motion)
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
void report(const sdv::injection::Inputs& inputs, uint32_t reading, sdv::link::Frame& state)
{
    namespace inject = sdv::injection;
    for (size_t corner = 0; corner < 4U; ++corner) {
        const bool rear = corner >= 2U;
        const bool flicker = !rear && (inputs.sensor == inject::Sensor::ObstacleFlicker) && !inputs.secondPulse;
        const bool blip = !rear && (inputs.sensor == inject::Sensor::ObstacleBlips) && ((reading % inject::kBlipEveryFrames) == 0U);
        const bool obstacle = (inputs.sensor == inject::Sensor::ObstacleClose) || flicker || blip || (rear && (inputs.sensor == inject::Sensor::ObstacleBehind));
        sdv::link::putLe16(state.payload.data() + (2U * corner), obstacle ? inject::kObstacleMm : kClearMm);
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

/* What the remote asks for during a test. */
void ask(const sdv::injection::Demands& asked, sdv::link::Frame& demands)
{
    demands.payload[0] = asked.throttlePct;
    demands.payload[1] = asked.brakePct;
    demands.payload[2] = static_cast<uint8_t>(asked.steeringPct);
    demands.payload[3] = asked.gear;
    demands.payload[4] = static_cast<uint8_t>((asked.hazard ? kButtonHazard : 0U) | (asked.rally ? kButtonRally : 0U));
}

}  // namespace

sdv::injection::Observation SimNode::observation() const
{
    sdv::injection::Observation seen;
    seen.throttlePct = lastCommand_.throttlePct;
    seen.brakePct = lastCommand_.brakePct;
    seen.steeringPct = lastCommand_.steeringPct;
    seen.gear = lastCommand_.gear;
    seen.safeState = (lastCommand_.flags & kFlagSafeState) != 0U;
    seen.hazard = (lastCommand_.flags & kFlagHazard) != 0U;
    seen.speedMmPerS = vehicle_.speedMmPerS();
    seen.testTag = lastTag_;
    seen.rearDeciDeg = lastCommand_.rearAngleDeciDeg;
    seen.emergencyBraking = (lastCommand_.flags & kFlagEmergencyBraking) != 0U;
    seen.brakingUnavailable = (lastCommand_.flags & kFlagEmergencyUnavailable) != 0U;
    seen.stabilityUnavailable = (lastCommand_.flags & kFlagStabilityUnavailable) != 0U;
    return seen;
}

void SimNode::add(const sdv::link::Frame& frame, uint32_t nowMs, Due& due)
{
    if (injector_.apply(frame, nowMs, due.packets[due.packetCount])) {
        ++due.packetCount;
    }
}

SimNode::Due SimNode::poll(uint32_t nowMs)
{
    Due due;
    if (nowMs - lastPeriodMs_ < kPeriodMs) {
        return due;
    }
    lastPeriodMs_ = nowMs;
    sdv::injection::Inputs inputs;
    const bool scripted = injector_.inputs(nowMs, inputs);

    sdv::link::Frame state = vehicle_.state(nowMs);
    if (scripted) {
        report(inputs, periodCount_, state);
    }
    state.counter = vehicleCounter_++;   // the counters go on even when the injector holds a frame back: the receiver then sees what is missing
    add(state, nowMs, due);

    sdv::link::Frame demands = remoteDemands(nowMs);
    if (scripted) {
        ask(inputs.demands, demands);
    }
    demands.counter = remoteCounter_++;
    add(demands, nowMs, due);

    Motion motion = vehicle_.motion(nowMs);
    if (scripted && (inputs.motion != sdv::injection::Motion::AsModelled)) {
        disturb(inputs, healthy_, vehicle_.frontRad(), periodCount_, motion);
    } else {
        healthy_ = motion;
    }
    sdv::link::Frame motionData = motionFrame(motion, nowMs);
    motionData.counter = vehicleCounter_++;
    add(motionData, nowMs, due);

    if ((periodCount_++ % 2U) == 0U) {
        sdv::link::Frame drive = vehicle_.drive(nowMs);
        drive.counter = vehicleCounter_++;
        add(drive, nowMs, due);
    }
    return due;
}

bool SimNode::accept(const uint8_t* uncheckedRaw, size_t uncheckedSize, uint32_t nowMs)
{
    sdv::link::Frame frame;   // the simulated vehicle checks what it receives, as the real one will
    DriveCommand command;
    if (sdv::link::decodeRaw(uncheckedRaw, uncheckedSize, frame) != sdv::link::DecodeStatus::Ok || !readDriveCommand(frame, command)) {
        return false;
    }
    lastCommand_ = command;
    lastTag_ = frame.testTag;
    vehicle_.command(command, nowMs);
    return true;
}

}  // namespace sdv::sim
