#include "sim_signals.hpp"

#include <array>

namespace sdv::sim {

namespace {

using sdv::link::Frame;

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
    return static_cast<uint16_t>(noise(nowMs, 3000, 11, 0, 1500));   // mm/s: a 1:10 truck at up to 5.4 km/h
}

uint16_t cornerAt(uint32_t nowMs, uint32_t corner)
{
    return static_cast<uint16_t>(noise(nowMs, 4000 + 1500 * corner, 20 + corner, 150, 2000));   // mm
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
    if (nearestMm < 300) {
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

Frame vehicleState(uint32_t nowMs)
{
    Frame f;
    f.unit = kUnitVehicle;
    f.type = kTypeVehicleState;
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
    f.type = kTypeVehicleDrive;
    f.timestampMs = nowMs;
    f.length = kVehicleDriveLength;
    f.payload[0] = static_cast<uint8_t>(gearAt(nowMs));
    sdv::link::putLe16(f.payload.data() + 1, static_cast<uint16_t>(static_cast<uint32_t>(speedAt(nowMs)) * 4U));   // rpm: 6000 at 1500 mm/s
    f.payload[3] = batteryAt(nowMs);
    f.payload[4] = static_cast<uint8_t>(noise(nowMs, 7000, 40, 35, 70));   // degrees C
    f.payload[5] = lightsAt(nowMs);
    f.payload[6] = warningsAt(nowMs);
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

}  // namespace sdv::sim
