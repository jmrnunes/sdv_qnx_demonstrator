#include "assist.hpp"

#include <cmath>

#include <algorithm>

#include "calibration_values.hpp"

namespace sdv::core {

namespace {

constexpr float kRadPerDeciDeg = 0.001745329F;
constexpr uint8_t kVehicleValid = 0x01U;   // of the vehicle state's flags

struct Inputs {
    BrakeInput brake;
    StabilityInput stability;
};

Inputs readInputs(const Region& region, uint64_t nowMs) noexcept
{
    VehicleState vehicle;
    DriveState drive;
    RemoteDemands remote;
    MotionState motion;
    uint64_t vehicleAtMs = 0U;
    uint64_t driveAtMs = 0U;
    uint64_t remoteAtMs = 0U;
    uint64_t motionAtMs = 0U;
    const bool haveVehicle = readConsistent(region.vehicle, vehicle, vehicleAtMs) && ((vehicle.flags & kVehicleValid) != 0U);
    const bool haveDrive = readConsistent(region.drive, drive, driveAtMs) && ((nowMs - driveAtMs) <= kStaleAfterMs);
    const bool haveRemote = readConsistent(region.remote, remote, remoteAtMs) && ((nowMs - remoteAtMs) <= kStaleAfterMs);
    const bool haveMotion = readConsistent(region.motion, motion, motionAtMs);
    const float speed = static_cast<float>(vehicle.speedMmPerS) / 1000.0F;

    Inputs in;
    BrakeInput& brake = in.brake;
    brake.nowMs = nowMs;
    brake.dataValid = haveVehicle && haveDrive && ((nowMs - vehicleAtMs) <= sdv::calibration::kStabilityMotionMaxAgeMs);
    brake.counter = vehicle.counter;
    brake.speedMps = haveVehicle ? speed : 0.0F;
    for (size_t corner = 0U; corner < brake.cornerM.size(); ++corner) {
        brake.cornerM[corner] = static_cast<float>(vehicle.cornerMm[corner]) / 1000.0F;
    }
    brake.gear = haveDrive ? drive.gear : static_cast<uint8_t>(0U);
    brake.throttleKnown = haveRemote;
    brake.throttlePct = remote.throttlePct;

    StabilityInput& stability = in.stability;
    stability.nowMs = nowMs;
    stability.speedValid = haveVehicle;
    stability.speedMps = haveVehicle ? speed : 0.0F;
    stability.speedAtMs = vehicleAtMs;
    stability.speedCounter = vehicle.counter;
    stability.speedTimeMs = vehicle.timestampMs;
    stability.reversing = haveDrive && (drive.gear == 'R');
    constexpr uint8_t kAll = kMotionAccelValid | kMotionRatesValid | kMotionSteeringValid;
    stability.motionValid = haveMotion && ((motion.validity & kAll) == kAll);
    stability.frontAngleRad = static_cast<float>(motion.frontSteerDeciDeg) * kRadPerDeciDeg;
    stability.axMps2 = static_cast<float>(motion.accelCmPerS2[0]) / 100.0F;
    stability.ayMps2 = static_cast<float>(motion.accelCmPerS2[1]) / 100.0F;
    stability.azMps2 = static_cast<float>(motion.accelCmPerS2[2]) / 100.0F;
    stability.rollRateRadps = static_cast<float>(motion.rateDeciDegPerS[0]) * kRadPerDeciDeg;
    stability.pitchRateRadps = static_cast<float>(motion.rateDeciDegPerS[1]) * kRadPerDeciDeg;
    stability.yawRateRadps = static_cast<float>(motion.rateDeciDegPerS[2]) * kRadPerDeciDeg;
    stability.motionAtMs = motionAtMs;
    stability.motionCounter = motion.counter;
    stability.motionTimeMs = motion.timestampMs;
    stability.rally = haveRemote && ((remote.buttons & kButtonRally) != 0U);
    return in;
}

}  // namespace

AssistReport reportOf(const DriveCommand& command) noexcept
{
    const auto state = static_cast<StabilityState>(command.assistState);
    AssistReport report;
    report.emergencyBraking = ((command.flags & kFlagEmergencyBraking) != 0U) ? 1U : 0U;
    report.emergencyUnavailable = ((command.flags & kFlagEmergencyUnavailable) != 0U) ? 1U : 0U;
    report.stabilityActing = ((state == StabilityState::Oversteer) || (state == StabilityState::Understeer)) ? 1U : 0U;
    report.stabilityUnavailable = ((command.flags & kFlagStabilityUnavailable) != 0U) ? 1U : 0U;
    return report;
}

AssistReport Assist::report(const DriveCommand& command) const noexcept
{
    AssistReport report = reportOf(command);
    report.emergencyWarning = (aboutToBrake_ && (report.emergencyBraking == 0U)) ? 1U : 0U;
    report.emergencyThrottleCut = throttleCut_ ? 1U : 0U;
    return report;
}

void Assist::setEmergencyOff(bool off) noexcept
{
    if (emergencyOff_ && !off) {
        brake_ = EmergencyBrake{};   // starts afresh
    }
    emergencyOff_ = off;
}

void Assist::apply(const Region& region, uint64_t nowMs, int16_t rearRequestDeciDeg, DriveCommand& command) noexcept
{
    Inputs in = readInputs(region, nowMs);
    in.stability.requestedRearDeciDeg = rearRequestDeciDeg;
    const StabilityOutput stability = stability_.step(in.stability);
    BrakeOutput brake;   // nothing done, unavailable
    if (!emergencyOff_) {
        brake = brake_.step(in.brake);
    }
    aboutToBrake_ = brake.warning;
    throttleCut_ = brake.throttleCut;

    command.rearAngleDeciDeg = stability.rearAngleDeciDeg;
    command.assistState = static_cast<uint8_t>(stability.state);
    if (stability.brakePct > 0U) {
        command.throttlePct = 0U;
        command.brakePct = std::max(command.brakePct, stability.brakePct);
    }
    if (stability.unavailable) {
        command.flags = static_cast<uint8_t>(command.flags | kFlagStabilityUnavailable);
    }
    if (brake.throttleCut) {   // eased, or braking (emergency_brake.hpp)
        command.throttlePct = static_cast<uint8_t>(std::lround(static_cast<float>(command.throttlePct) * brake.throttleScale));
    }
    if (brake.braking) {
        command.brakePct = std::max(command.brakePct, brake.brakePct);
        command.flags = static_cast<uint8_t>(command.flags | kFlagEmergencyBraking);
    }
    if (brake.unavailable) {
        command.flags = static_cast<uint8_t>(command.flags | kFlagEmergencyUnavailable);
    }
}

}  // namespace sdv::core
