#include "control_logic.hpp"

#include <algorithm>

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

/* The gear byte of a safe state. A current gear is repeated, which changes nothing. When the gear is not known, Park is commanded only if a current speed shows a
 * standstill (Park engaged on a moving vehicle locks the drive wheels); otherwise no gear is commanded. A gear that is no longer current is never repeated: it
 * may not be the engaged one any more. */
uint8_t safeStateGear(bool driveFresh, uint8_t driveGear, bool standstill) noexcept
{
    if (driveFresh && isGear(driveGear)) {
        return driveGear;
    }
    return standstill ? static_cast<uint8_t>('P') : kGearKeep;
}

uint8_t clampBrake(uint8_t value) noexcept
{
    return (value > 100U) ? static_cast<uint8_t>(100U) : value;
}

int8_t clampSteering(int8_t value) noexcept
{
    if (value < -100) {
        return static_cast<int8_t>(-100);
    }
    return (value > 100) ? static_cast<int8_t>(100) : value;   // the demand is limited to -100 (left) .. +100 (right)
}

/* The driver's steering with the trim added: the trim (-100 to +100 of its travel, right positive) is limited to kTrimAuthorityPct of the steering range, and the
 * sum to the range. */
int8_t trimmedSteering(const RemoteDemands& remote) noexcept
{
    const int trim = std::max(-100, std::min(100, static_cast<int>(remote.trimPct)));
    const int sum = static_cast<int>(clampSteering(remote.steeringPct)) + ((trim * kTrimAuthorityPct) / 100);
    return clampSteering(static_cast<int8_t>(std::max(-100, std::min(100, sum))));
}

}  // namespace

uint64_t CommandTiming::timerMs() const noexcept
{
    return lastMs_ + kCommandPeriodMs + (flowing_ ? kMotionLateMs : 0U);
}

uint64_t CommandTiming::waitMs(uint64_t nowMs) const noexcept
{
    return (nowMs >= timerMs()) ? 0U : (timerMs() - nowMs);
}

bool CommandTiming::due(uint64_t nowMs, uint32_t motionSequence) noexcept
{
    const bool fresher = (motionSequence != answered_) && ((motionSequence & 1U) == 0U);   // odd: being written
    const bool answer = fresher && ((nowMs - lastMs_) >= kCommandMinGapMs);
    if (!answer && (nowMs < timerMs())) {
        return false;
    }
    if (answer) {
        answered_ = motionSequence;
        motionAtMs_ = nowMs;
        flowing_ = true;
    } else {
        flowing_ = flowing_ && ((nowMs - motionAtMs_) <= (2U * kCommandPeriodMs));
    }
    lastMs_ = nowMs;
    return true;
}

uint8_t GearGuard::select(uint8_t lever, uint8_t reported, bool standstill) noexcept
{
    if (standstill && isGear(lever)) {
        accepted_ = lever;
    } else if (!isGear(accepted_) && isGear(reported)) {
        accepted_ = reported;
    }
    return accepted_;
}

bool SourceReturn::trusted(bool current, uint64_t ageMs, uint64_t nowMs) noexcept
{
    if (!current) {
        lost_ = true;
        counting_ = false;
        return false;
    }
    if (!lost_) {
        return true;
    }
    if (ageMs > kReturnGapMs) {
        counting_ = false;
        return false;
    }
    if (!counting_) {
        counting_ = true;
        goodSinceMs_ = nowMs;
    }
    lost_ = (nowMs - goodSinceMs_) < kReturnAfterMs;
    return !lost_;
}

Decision decide(const Region& region, uint64_t nowMs, DecisionMemory& memory)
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

    const bool motorTurns = driveFresh && (drive.motorRpm > kStandstillRpm);   // a second witness against a speed that is stuck at zero
    const bool standstill = vehicleFresh && (vehicle.speedMmPerS <= kStandstillMmPerS) && !motorTurns;   // an old speed proves nothing

    const uint64_t vehicleAgeMs = vehicleFresh && driveFresh ? nowMs - std::min(vehicleAtMs, driveAtMs) : 0U;
    const bool vehicleTrusted = memory.vehicle.trusted(vehicleFresh && driveFresh, vehicleAgeMs, nowMs);
    const bool remoteTrusted = memory.remote.trusted(remoteFresh, remoteFresh ? nowMs - remoteAtMs : 0U, nowMs);

    Decision decision;
    if (!vehicleTrusted) {
        decision.mode = CommandMode::VehicleStale;
    } else if (!remoteTrusted) {
        decision.mode = CommandMode::RemoteStale;
    } else {
        decision.mode = CommandMode::Normal;
    }

    DriveCommand& command = decision.command;
    if (decision.mode != CommandMode::Normal) {
        command.throttlePct = 0U;
        command.brakePct = kSafeStateBrakePct;
        command.steeringPct = 0;
        if (remoteFresh) {   // the driver is heard: never less brake than they ask for
            command.brakePct = std::max(kSafeStateBrakePct, clampBrake(remote.brakePct));
        }
        if (remoteTrusted) {   // the driver is still there: the safe state takes the throttle, not their steering
            command.steeringPct = trimmedSteering(remote);
        }
        command.gear = safeStateGear(driveFresh, drive.gear, standstill);
        command.flags = static_cast<uint8_t>(kFlagHazard | kFlagSafeState);
        return decision;
    }

    command.brakePct = clampBrake(remote.brakePct);
    command.throttlePct = (command.brakePct > 0U) ? static_cast<uint8_t>(0U) : ((remote.throttlePct > kMaxThrottlePct) ? kMaxThrottlePct : remote.throttlePct);
    command.steeringPct = trimmedSteering(remote);
    command.gear = memory.gear.select(remote.gearRequest, drive.gear, standstill);
    command.flags = ((remote.buttons & 0x01U) != 0U) ? kFlagHazard : static_cast<uint8_t>(0U);
    return decision;
}

size_t encodeCommand(const DriveCommand& command, uint32_t counter, uint32_t timestampMs, uint8_t* out, size_t capacity, uint16_t testTag)
{
    sdv::link::Frame frame;
    frame.unit = kUnitCore;
    frame.type = kTypeDriveCommand;
    frame.counter = counter;
    frame.timestampMs = timestampMs;
    frame.testTag = testTag;
    frame.length = static_cast<uint8_t>(kDriveCommandLength);
    frame.payload[0] = command.throttlePct;
    frame.payload[1] = command.brakePct;
    frame.payload[2] = static_cast<uint8_t>(command.steeringPct);
    frame.payload[3] = command.gear;
    frame.payload[4] = command.flags;
    sdv::link::putLe16(&frame.payload[5], static_cast<uint16_t>(command.rearAngleDeciDeg));
    frame.payload[7] = command.assistState;
    frame.payload[8] = command.body;
    frame.payload[9] = 0U;   // error code: none. Only the gateway's failsafe sets one (esp32/common/sim_signals.hpp, kErrorCoreOut)
    return sdv::link::encodeWire(frame, out, capacity);
}

}  // namespace sdv::core
