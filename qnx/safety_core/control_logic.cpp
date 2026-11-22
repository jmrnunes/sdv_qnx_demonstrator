#include "control_logic.hpp"

namespace sdv::core {

namespace {

bool fresh(bool haveState, uint64_t publishedAtMs, uint64_t nowMs) noexcept
{
    return haveState && (nowMs >= publishedAtMs) && ((nowMs - publishedAtMs) <= kStaleAfterMs);
}

bool isGear(uint8_t value) noexcept
{
    return (value == 'P') || (value == 'R') || (value == 'N') || (value == 'D');
}

int8_t clampSteering(int8_t value) noexcept
{
    if (value < -100) {
        return static_cast<int8_t>(-100);
    }
    return (value > 100) ? static_cast<int8_t>(100) : value;   // the demand is limited to -100 (left) .. +100 (right)
}

}  // namespace

Decision decide(const Region& region, uint64_t nowMs)
{
    RemoteDemands remote;
    DriveState drive;
    VehicleState vehicle;
    uint64_t remoteAtMs = 0U;
    uint64_t driveAtMs = 0U;
    uint64_t vehicleAtMs = 0U;
    // read first, then judge: the time stamp is an output of the read, so it must not be an argument of the same call
    const bool haveRemote = readConsistent(region.remote, remote, remoteAtMs);
    const bool haveDrive = readConsistent(region.drive, drive, driveAtMs);
    const bool haveVehicle = readConsistent(region.vehicle, vehicle, vehicleAtMs);
    const bool remoteFresh = fresh(haveRemote, remoteAtMs, nowMs);
    const bool driveFresh = fresh(haveDrive, driveAtMs, nowMs);
    const bool vehicleFresh = fresh(haveVehicle, vehicleAtMs, nowMs);

    Decision decision;
    if (!vehicleFresh || !driveFresh) {
        decision.mode = CommandMode::VehicleStale;
    } else if (!remoteFresh) {
        decision.mode = CommandMode::RemoteStale;
    } else {
        decision.mode = CommandMode::Normal;
    }

    DriveCommand& command = decision.command;
    if (decision.mode != CommandMode::Normal) {
        command.throttlePct = 0U;
        command.brakePct = kSafeStateBrakePct;
        command.steeringPct = 0;
        command.gear = driveFresh && isGear(drive.gear) ? drive.gear : static_cast<uint8_t>('P');
        command.flags = static_cast<uint8_t>(kFlagHazard | kFlagSafeState);
        return decision;
    }

    command.brakePct = (remote.brakePct > 100U) ? static_cast<uint8_t>(100U) : remote.brakePct;
    command.throttlePct = (command.brakePct > 0U) ? static_cast<uint8_t>(0U) : ((remote.throttlePct > kMaxThrottlePct) ? kMaxThrottlePct : remote.throttlePct);
    command.steeringPct = clampSteering(remote.steeringPct);
    command.gear = drive.gear;   // keep the vehicle's gear unless a change is allowed
    if (isGear(remote.gearRequest) && (vehicle.speedMmPerS <= kStandstillMmPerS)) {
        command.gear = remote.gearRequest;
    }
    command.flags = ((remote.buttons & 0x01U) != 0U) ? kFlagHazard : static_cast<uint8_t>(0U);
    return decision;
}

size_t encodeCommand(const DriveCommand& command, uint32_t counter, uint32_t timestampMs, uint8_t* out, size_t capacity)
{
    sdv::link::Frame frame;
    frame.unit = kUnitCore;
    frame.type = kTypeDriveCommand;
    frame.counter = counter;
    frame.timestampMs = timestampMs;
    frame.length = static_cast<uint8_t>(kDriveCommandLength);
    frame.payload[0] = command.throttlePct;
    frame.payload[1] = command.brakePct;
    frame.payload[2] = static_cast<uint8_t>(command.steeringPct);
    frame.payload[3] = command.gear;
    frame.payload[4] = command.flags;
    return sdv::link::encodeWire(frame, out, capacity);
}

}  // namespace sdv::core
