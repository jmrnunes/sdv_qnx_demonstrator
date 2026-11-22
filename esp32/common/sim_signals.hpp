/* Simulated vehicle and remote signals, for developing the safety core, the cluster and the link before the real vehicle and remote exist
 * (docs/architecture/link_frame.md, "Types in use so far"; C++17, no operating system, no heap, so the gateway firmware in its simulation build and the
 * test tool on the Pi use the same code).
 *
 * These are made-up signals, not the signal table of vehicle_api.md, which is not written; they are replaced when it is. Every value is a function of
 * the time `nowMs` (smooth pseudo-random: a hash of the time bucket, interpolated), so a receiver can work out what it should have seen and the
 * same moment always gives the same value. The values are consistent with each other (no speed in Park, the engine speed follows the speed, the brake
 * lamp follows the brake demand, the obstacle warning follows the corner distances), so that a screen showing them looks like a vehicle.
 *
 * Types (the payload layouts are little-endian, byte by byte, like every payload):
 *   1  vehicle  four corner distances in mm (u16 each), speed in mm/s (u16), flags (u8, bit 0 = valid)                        11 bytes
 *   2  vehicle  gear (u8: 'P' 'R' 'N' 'D'), motor speed in rpm (u16), battery in percent (u8), motor temperature in degrees C (u8),
 *               lights (u8, bits below), warnings (u8, bits below)                                                              7 bytes
 *   3  remote   throttle demand in percent (u8), brake demand in percent (u8), steering demand in percent (i8, -100 left to +100 right),
 *               gear request (u8, as the gear), buttons (u8, bit 0 hazard lights, bit 1 horn)                                  5 bytes */
#pragma once

#include <cstdint>

#include "frame.hpp"

namespace sdv::sim {

constexpr uint8_t kUnitVehicle = 1;
constexpr uint8_t kUnitRemote = 2;
constexpr uint8_t kTypeVehicleState = 1;
constexpr uint8_t kTypeVehicleDrive = 2;
constexpr uint8_t kTypeRemoteDemands = 3;
constexpr uint8_t kVehicleStateLength = 11;
constexpr uint8_t kVehicleDriveLength = 7;
constexpr uint8_t kRemoteDemandsLength = 5;

/* Bits of the lights byte of type 2. */
constexpr uint8_t kLightLeftBlinker = 0x01;
constexpr uint8_t kLightRightBlinker = 0x02;
constexpr uint8_t kLightLowBeam = 0x04;
constexpr uint8_t kLightHighBeam = 0x08;
constexpr uint8_t kLightBrake = 0x10;
constexpr uint8_t kLightHazard = 0x20;

/* Bits of the warnings byte of type 2. */
constexpr uint8_t kWarnAbs = 0x01;
constexpr uint8_t kWarnObstacle = 0x02;
constexpr uint8_t kWarnFault = 0x04;
constexpr uint8_t kWarnBattery = 0x08;

/* Bits of the buttons byte of type 3. */
constexpr uint8_t kButtonHazard = 0x01;
constexpr uint8_t kButtonHorn = 0x02;

/* The frames at time `nowMs` (the sender's milliseconds since it started). The caller sets the counter: one counter per unit, shared by every type that
 * unit sends (the vehicle's type 1 and type 2 frames count together), as link_frame.md defines it. */
sdv::link::Frame vehicleState(uint32_t nowMs);
sdv::link::Frame vehicleDrive(uint32_t nowMs);
sdv::link::Frame remoteDemands(uint32_t nowMs);

}  // namespace sdv::sim
