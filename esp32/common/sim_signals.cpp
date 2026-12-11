#include "sim_signals.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "calibration_values.hpp"

namespace sdv::sim {

namespace {

using sdv::link::Frame;
namespace cal = sdv::calibration;

constexpr float kRadPerDegree = 0.01745329F;
constexpr uint32_t kMmPerSPerThrottlePct = 180U;       // 18 m/s at full throttle
constexpr uint32_t kGainMmPerS2 = 14400U;              // the fastest it speeds up
constexpr uint32_t kCoastMmPerS2 = 1200U;
constexpr float kAccelNoiseMps2 = 0.05F;               // keeps successive readings apart, as a real sensor's noise does
constexpr float kRateNoiseRadps = 0.004F;
constexpr float kRollRadPerMps2 = 0.0105F;             // the body leans about 6 degrees per g of cornering (made up)
constexpr float kPitchRadPerMps2 = 0.0053F;            // and tips about 3 degrees per g of speeding up or braking (made up)
constexpr float kMostTiltRad = 0.21F;                  // 12 degrees: the springs are at their stops
constexpr float kBodyResponseS = 0.25F;                // the body takes about this long to lean

/* A well-mixed 32-bit hash of two numbers (integer finaliser steps), so that neighbouring buckets give unrelated values. */
uint32_t hash(uint32_t bucket, uint32_t seed)
{
    uint32_t x = (bucket * 0x9E3779B1U) ^ (seed * 0x85EBCA6BU);
    x ^= x >> 16;
    x *= 0x7FEB352DU;
    x ^= x >> 15;
    x *= 0x846CA68BU;
    x ^= x >> 16;
    return x;
}

/* Smooth pseudo-random value between lowValue and highValue that changes over about periodMs: the hash of each period is a target and the value moves to
 * the next one along a smooth step. Integer arithmetic only; the result is in the unit of the arguments. */
uint32_t noise(uint32_t nowMs, uint32_t periodMs, uint32_t seed, uint32_t lowValue, uint32_t highValue)
{
    const uint32_t bucket = nowMs / periodMs;
    const uint32_t phase = ((nowMs % periodMs) * 1024U) / periodMs;   // 0..1023
    const uint32_t smooth = (phase * phase * (3U * 1024U - 2U * phase)) / (1024U * 1024U);   // 3p^2 - 2p^3, scaled to 0..1024
    const uint32_t from = hash(bucket, seed) % 1024U;
    const uint32_t to = hash(bucket + 1U, seed) % 1024U;
    const uint32_t mixed = (from * (1024U - smooth) + to * smooth) / 1024U;   // 0..1023
    return lowValue + (((highValue - lowValue) * mixed) / 1023U);
}

constexpr uint32_t kGearStepMs = 8000;
constexpr std::array<char, 8> kGearCycle = {'P', 'D', 'D', 'D', 'N', 'D', 'R', 'D'};

char gearAt(uint32_t nowMs)
{
    return kGearCycle[(nowMs / kGearStepMs) % kGearCycle.size()];
}

uint16_t speedAt(uint32_t nowMs)
{
    const char gear = gearAt(nowMs);
    if (gear == 'P' || gear == 'N') {
        return 0;
    }
    return static_cast<uint16_t>(noise(nowMs, 3000, 11, 0, 18000));   // mm/s, full-size: up to 65 km/h
}

uint16_t cornerAt(uint32_t nowMs, uint32_t corner)
{
    return static_cast<uint16_t>(noise(nowMs, 4000 + 1500 * corner, 20 + corner, 1800, 48000));   // mm, full-size
}

uint8_t batteryAt(uint32_t nowMs)
{
    return static_cast<uint8_t>(100U - ((nowMs / 30000U) % 80U));   // percent: 1 % per 30 s, restarting at 100 after 80 steps
}

uint8_t brakeDemandAt(uint32_t nowMs);

uint8_t throttleDemandAt(uint32_t nowMs)
{
    if (gearAt(nowMs) == 'P' || gearAt(nowMs) == 'N') {
        return 0;
    }
    const uint32_t raw = noise(nowMs, 3000, 11, 0, 100);   // the same shape as the speed, so the speed follows the demand
    return brakeDemandAt(nowMs) > 0 ? 0 : static_cast<uint8_t>(raw);
}

uint8_t brakeDemandAt(uint32_t nowMs)
{
    const uint32_t raw = noise(nowMs, 5000, 31, 0, 100);
    return raw > 70 ? static_cast<uint8_t>(raw - 70) : 0;   // brakes now and then, the rest of the time none
}

uint8_t lightsAt(uint32_t nowMs)
{
    uint8_t lights = 0;
    const uint32_t cycleMs = nowMs % 20000;
    const bool blinkPhase = (nowMs / 400) % 2 == 0;   // 1.25 Hz
    if (cycleMs >= 4000 && cycleMs < 8000 && blinkPhase) {
        lights |= kLightLeftBlinker;
    }
    if (cycleMs >= 12000 && cycleMs < 16000 && blinkPhase) {
        lights |= kLightRightBlinker;
    }
    if ((nowMs % 40000) < 30000) {
        lights |= kLightLowBeam;
    }
    if ((nowMs % 60000) >= 45000) {
        lights |= kLightHighBeam;
    }
    if (brakeDemandAt(nowMs) > 0) {
        lights |= kLightBrake;
    }
    return lights;
}

uint8_t warningsAt(uint32_t nowMs)
{
    uint8_t warnings = 0;
    uint16_t nearestMm = 0xFFFF;
    for (uint32_t corner = 0; corner < 4; ++corner) {
        if (cornerAt(nowMs, corner) < nearestMm) {
            nearestMm = cornerAt(nowMs, corner);
        }
    }
    if (nearestMm < 3600) {
        warnings |= kWarnObstacle;
    }
    if (batteryAt(nowMs) < 25) {
        warnings |= kWarnBattery;
    }
    if ((nowMs % 90000) < 3000) {
        warnings |= kWarnFault;
    }
    if (brakeDemandAt(nowMs) > 60) {
        warnings |= kWarnAbs;   // a hard stop engages the anti-lock lamp
    }
    return warnings;
}

}  // namespace

/* See sim_signals.hpp. */
float frontRadians(int8_t commandPct)
{
    const auto& table = cal::kSteeringWheelTable;
    const float command = static_cast<float>(commandPct < -100 ? -100 : (commandPct > 100 ? 100 : commandPct));
    for (size_t k = 1; k < table.size(); ++k) {
        if (command <= table[k].wheelPct) {
            const float share = (command - table[k - 1].wheelPct) / (table[k].wheelPct - table[k - 1].wheelPct);
            return (table[k - 1].angleDeg + share * (table[k].angleDeg - table[k - 1].angleDeg)) * kRadPerDegree;
        }
    }
    return table.back().angleDeg * kRadPerDegree;
}

/* See sim_signals.hpp. The table's angle falls as its position rises (command -100 is full left, angle positive left). */
float steeringShare(float angleDeg)
{
    const auto& table = cal::kSteeringWheelTable;
    float pct = table.back().wheelPct;
    for (size_t k = 1; k < table.size(); ++k) {
        if (angleDeg >= table[k].angleDeg) {
            const float share = (table[k - 1].angleDeg - angleDeg) / (table[k - 1].angleDeg - table[k].angleDeg);
            pct = table[k - 1].wheelPct + share * (table[k].wheelPct - table[k - 1].wheelPct);
            break;
        }
    }
    return -std::clamp(pct, -100.0F, 100.0F) / 100.0F;
}

namespace {

float rearRadians(int16_t deciDegrees)
{
    return (static_cast<float>(deciDegrees) / 10.0F) * kRadPerDegree;
}

/* A value between -1 and 1 that changes from reading to reading. */
float jitter(uint32_t reading, uint32_t seed)
{
    return (static_cast<float>(hash(reading, seed) % 2001U) / 1000.0F) - 1.0F;
}

/* How far the body leans on its springs under an acceleration, once it has settled. */
float tilt(float mps2, float radPerMps2)
{
    const float angle = mps2 * radPerMps2;
    return angle > kMostTiltRad ? kMostTiltRad : (angle < -kMostTiltRad ? -kMostTiltRad : angle);
}

/* The motion of a vehicle that follows its wheels without sliding. */
Motion following(uint32_t reading, float speedMps, float axMps2, float frontRad, float rearRad)
{
    Motion motion;
    const float yaw = speedMps * (std::tan(frontRad) - std::tan(rearRad)) / cal::kVehicleWheelbaseM;
    motion.axMps2 = axMps2 + kAccelNoiseMps2 * jitter(reading, 61);
    motion.ayMps2 = speedMps * yaw + kAccelNoiseMps2 * jitter(reading, 62);
    motion.azMps2 = kAccelNoiseMps2 * jitter(reading, 63);
    motion.rollRateRadps = kRateNoiseRadps * jitter(reading, 64);
    motion.pitchRateRadps = kRateNoiseRadps * jitter(reading, 65);
    motion.yawRateRadps = yaw + kRateNoiseRadps * jitter(reading, 66);
    motion.rollRad = tilt(motion.ayMps2, kRollRadPerMps2);     // turning left, the right side goes down
    motion.pitchRad = tilt(motion.axMps2, kPitchRadPerMps2);   // speeding up, the nose goes up
    return motion;
}

int16_t scaled(float value, float perUnit)
{
    const float result = std::round(value * perUnit);
    return static_cast<int16_t>(result > 32767.0F ? 32767.0F : (result < -32768.0F ? -32768.0F : result));
}

}  // namespace

Frame vehicleState(uint32_t nowMs)
{
    Frame f;
    f.unit = kUnitVehicle;
    f.type = kTypeVehicle;   // as a part: vehicleFrame() makes the frame that is sent
    f.timestampMs = nowMs;
    f.length = kVehicleStateLength;
    for (uint32_t corner = 0; corner < 4; ++corner) {
        sdv::link::putLe16(f.payload.data() + 2U * corner, cornerAt(nowMs, corner));
    }
    sdv::link::putLe16(f.payload.data() + 8, speedAt(nowMs));
    f.payload[10] = 1;
    return f;
}

Frame vehicleDrive(uint32_t nowMs)
{
    Frame f;
    f.unit = kUnitVehicle;
    f.type = kTypeVehicle;
    f.timestampMs = nowMs;
    f.length = kVehicleDriveLength;
    f.payload[0] = static_cast<uint8_t>(gearAt(nowMs));
    sdv::link::putLe16(f.payload.data() + 1, static_cast<uint16_t>(static_cast<uint32_t>(speedAt(nowMs)) / 3U));   // rpm: 6000 at 18 m/s
    f.payload[3] = batteryAt(nowMs);
    f.payload[4] = static_cast<uint8_t>(noise(nowMs, 7000, 40, 35, 70));   // degrees C
    f.payload[5] = lightsAt(nowMs);
    f.payload[6] = warningsAt(nowMs);
    return f;
}

Frame vehicleFrame(const Frame& state, const Frame& motion, const Frame& drive, uint8_t parts)
{
    Frame f;
    f.unit = kUnitVehicle;
    f.type = kTypeVehicle;
    f.timestampMs = state.timestampMs;
    f.length = kVehicleLength;
    f.payload[0] = static_cast<uint8_t>(parts & kPartsAll);
    if ((parts & kPartState) != 0U) {
        std::copy_n(state.payload.begin(), kVehicleStateLength, f.payload.begin() + kVehicleStateOffset);
    }
    if ((parts & kPartMotion) != 0U) {
        std::copy_n(motion.payload.begin(), kVehicleMotionLength, f.payload.begin() + kVehicleMotionOffset);
    }
    if ((parts & kPartDrive) != 0U) {
        std::copy_n(drive.payload.begin(), kVehicleDriveLength, f.payload.begin() + kVehicleDriveOffset);
    }
    return f;
}

Frame remoteDemands(uint32_t nowMs)
{
    Frame f;
    f.unit = kUnitRemote;
    f.type = kTypeRemoteDemands;
    f.timestampMs = nowMs;
    f.length = kRemoteDemandsLength;
    f.payload[0] = throttleDemandAt(nowMs);
    f.payload[1] = brakeDemandAt(nowMs);
    f.payload[2] = static_cast<uint8_t>(static_cast<int8_t>(static_cast<int32_t>(noise(nowMs, 2500, 50, 0, 200)) - 100));
    f.payload[3] = static_cast<uint8_t>(gearAt(nowMs));
    f.payload[4] = static_cast<uint8_t>(((nowMs % 30000) < 2000 ? kButtonHazard : 0) | ((nowMs % 15000) < 300 ? kButtonHorn : 0));
    return f;
}

Frame motionFrame(const Motion& motion, uint32_t nowMs)
{
    constexpr float kCmPerM = 100.0F;
    constexpr float kDeciDegPerRad = 572.9578F;
    Frame f;
    f.unit = kUnitVehicle;
    f.type = kTypeVehicle;
    f.timestampMs = nowMs;
    f.length = kVehicleMotionLength;
    f.payload[0] = motion.validity;
    const std::array<int16_t, 9> values{scaled(motion.axMps2, kCmPerM),           scaled(motion.ayMps2, kCmPerM),
                                        scaled(motion.azMps2, kCmPerM),           scaled(motion.rollRateRadps, kDeciDegPerRad),
                                        scaled(motion.pitchRateRadps, kDeciDegPerRad), scaled(motion.yawRateRadps, kDeciDegPerRad),
                                        scaled(motion.rollRad, kDeciDegPerRad),   scaled(motion.pitchRad, kDeciDegPerRad),
                                        scaled(motion.frontSteerRad, kDeciDegPerRad)};
    for (size_t k = 0; k < values.size(); ++k) {
        sdv::link::putLe16(f.payload.data() + 1 + 2 * k, static_cast<uint16_t>(values[k]));
    }
    return f;
}

Frame vehicleMotion(uint32_t nowMs)
{
    constexpr uint32_t kSpanMs = 100;
    const uint32_t before = nowMs >= kSpanMs ? nowMs - kSpanMs : 0;
    const float speed = static_cast<float>(speedAt(nowMs)) / 1000.0F;
    const float ax = (speed - static_cast<float>(speedAt(before)) / 1000.0F) / (static_cast<float>(kSpanMs) / 1000.0F);
    const auto steering = static_cast<int8_t>(remoteDemands(nowMs).payload[2]);
    const float front = frontRadians(steering);
    Motion motion = following(nowMs, speed, ax, front, 0.0F);
    motion.frontSteerRad = front;
    return motionFrame(motion, nowMs);
}

Frame driveCommandFrame(const DriveCommand& command)
{
    Frame f;
    f.unit = kUnitCore;
    f.type = kTypeDriveCommand;
    f.length = kDriveCommandLength;
    f.payload[0] = command.throttlePct;
    f.payload[1] = command.brakePct;
    f.payload[2] = static_cast<uint8_t>(command.steeringPct);
    f.payload[3] = command.gear;
    f.payload[4] = command.flags;
    sdv::link::putLe16(f.payload.data() + 5, static_cast<uint16_t>(command.rearAngleDeciDeg));
    f.payload[7] = command.assistState;
    f.payload[8] = command.body;
    f.payload[9] = command.errorCode;
    return f;
}

bool readDriveCommand(const Frame& frame, DriveCommand& command)
{
    if (frame.unit != kUnitCore || frame.type != kTypeDriveCommand || frame.length != kDriveCommandLength) {
        return false;
    }
    command.throttlePct = frame.payload[0];
    command.brakePct = frame.payload[1];
    command.steeringPct = static_cast<int8_t>(frame.payload[2]);
    command.gear = frame.payload[3];
    command.flags = frame.payload[4];
    command.rearAngleDeciDeg = static_cast<int16_t>(sdv::link::getLe16(frame.payload.data() + 5));
    command.assistState = frame.payload[7];
    command.body = frame.payload[8];
    command.errorCode = frame.payload[9];
    return true;
}

void SimVehicle::command(const DriveCommand& command, uint32_t nowMs)
{
    advance(nowMs);
    command_ = command;
    lastCommandMs_ = nowMs;
    haveCommand_ = true;
    if (speedMmPerS_ == 0 && (command.gear == 'P' || command.gear == 'R' || command.gear == 'N' || command.gear == 'D')) {
        gear_ = command.gear;   // the gear changes only at standstill
    }
}

/* Full-size: the speed moves towards 180 mm/s per percent of throttle (18 m/s at 100 %), at most 14.4 m/s^2; a full brake slows it as calibrated; with neither,
 * it coasts down at 1.2 m/s^2. In Park and Neutral nothing drives. A missing command for kCommandTimeoutMs is the vehicle's own safe state: no throttle,
 * 40 % brake. Integer arithmetic on the elapsed milliseconds. */
void SimVehicle::advance(uint32_t nowMs)
{
    const uint32_t elapsedMs = nowMs - lastStepMs_;
    lastStepMs_ = nowMs;
    const bool timedOut = !haveCommand_ || (nowMs - lastCommandMs_ > kCommandTimeoutMs);
    ownSafeState_ = timedOut;
    uint32_t throttlePct = timedOut ? 0U : command_.throttlePct;
    uint32_t brakePct = timedOut ? 40U : command_.brakePct;
    if (throttlePct > 100U) {
        throttlePct = 100U;
    }
    if (brakePct > 100U) {
        brakePct = 100U;
    }
    const bool drives = (gear_ == 'D' || gear_ == 'R') && brakePct == 0U;
    const uint32_t targetMmPerS = drives ? throttlePct * kMmPerSPerThrottlePct : 0U;
    uint32_t speed = speedMmPerS_;
    if (speed < targetMmPerS) {
        const uint32_t gain = (kGainMmPerS2 * elapsedMs) / 1000U;
        speed = (targetMmPerS - speed < gain) ? targetMmPerS : speed + gain;
    } else {
        const auto fullBrake = static_cast<uint32_t>(cal::kBrakeFullDecelMps2 * 1000.0F);
        const uint32_t decelMmPerS2 = (brakePct > 0U) ? (fullBrake * brakePct) / 100U : kCoastMmPerS2;
        const uint32_t loss = (decelMmPerS2 * elapsedMs) / 1000U;
        speed = (speed - targetMmPerS < loss) ? targetMmPerS : speed - loss;
    }
    speedMmPerS_ = static_cast<uint16_t>(speed);
}

Motion SimVehicle::motion(uint32_t nowMs)
{
    advance(nowMs);
    const float frontApplied = frontRadians(command_.steeringPct);
    const float rearApplied = rearRadians(command_.rearAngleDeciDeg);
    const float seconds = motionCount_ == 0 ? 0.05F : static_cast<float>(nowMs - motionMs_) / 1000.0F;
    const float share = seconds / (cal::kSteeringResponseS + seconds);   // the wheels follow what the servos are told
    frontRad_ += share * (frontApplied - frontRad_);
    rearRad_ += share * (rearApplied - rearRad_);
    const float speed = static_cast<float>(speedMmPerS_) / 1000.0F;
    const float ax = (motionCount_ == 0 || seconds <= 0.0F) ? 0.0F : (speed - static_cast<float>(motionSpeedMmPerS_) / 1000.0F) / seconds;
    motionMs_ = nowMs;
    motionSpeedMmPerS_ = speedMmPerS_;
    Motion motion = following(motionCount_++, speed, ax, frontRad_, rearRad_);
    const float lean = seconds / (kBodyResponseS + seconds);   // the body takes its time; its rates are what that movement is
    const float rollStep = lean * (motion.rollRad - rollRad_);
    const float pitchStep = lean * (motion.pitchRad - pitchRad_);
    rollRad_ += rollStep;
    pitchRad_ += pitchStep;
    motion.rollRad = rollRad_;
    motion.pitchRad = pitchRad_;
    if (seconds > 0.0F) {
        motion.rollRateRadps += rollStep / seconds;
        motion.pitchRateRadps -= pitchStep / seconds;          // a rate about y (left) is positive nose down
    }
    motion.frontSteerRad = frontApplied;
    return motion;
}

Frame SimVehicle::state(uint32_t nowMs)
{
    advance(nowMs);
    Frame f = vehicleState(nowMs);   // corners and flags as before; the speed is the model's
    sdv::link::putLe16(f.payload.data() + 8, speedMmPerS_);
    return f;
}

Frame SimVehicle::drive(uint32_t nowMs)
{
    advance(nowMs);
    Frame f = vehicleDrive(nowMs);   // battery and temperature as before; the lights are the core's
    f.payload[0] = gear_;
    sdv::link::putLe16(f.payload.data() + 1, static_cast<uint16_t>(static_cast<uint32_t>(speedMmPerS_) / 3U));
    uint8_t lights = 0;
    const bool blinkLit = ((nowMs / 400U) % 2U) == 0U;
    if (blinkLit && (command_.body & kBodyLeftIndicator) != 0U) {
        lights |= kLightLeftBlinker;
    }
    if (blinkLit && (command_.body & kBodyRightIndicator) != 0U) {
        lights |= kLightRightBlinker;
    }
    if ((command_.body & kBodyLowBeam) != 0U) {
        lights |= kLightLowBeam;
    }
    if ((command_.body & kBodyHighBeam) != 0U) {
        lights |= kLightHighBeam;
    }
    const bool braking = ownSafeState_ || command_.brakePct > 0U;
    if (braking) {
        lights |= kLightBrake;
    }
    if (ownSafeState_ || (command_.flags & kFlagHazard) != 0U) {
        lights |= kLightHazard;
    }
    f.payload[5] = lights;
    uint8_t warnings = static_cast<uint8_t>(f.payload[6] & ~kWarnAbs);
    if (!ownSafeState_ && command_.brakePct > 60U) {
        warnings |= kWarnAbs;
    }
    f.payload[6] = warnings;
    return f;
}

}  // namespace sdv::sim
