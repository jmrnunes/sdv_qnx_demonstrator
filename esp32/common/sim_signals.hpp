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
 *               gear request (u8, as the gear), buttons (u8, bit 0 hazard lights, bit 1 horn)                                  5 bytes
 *   4  core     (unit 3, the safety core, sent through the gateway to the vehicle) the drive command: throttle, brake, steering, gear (as above, or 0:
 *               keep the engaged gear), flags (bit 0 hazard lights, bit 1 safe state: the core has taken the throttle away)    5 bytes
 *
 * The functions below are open loop: the values depend on the time only. SimVehicle is closed loop: a small model of the vehicle that obeys the drive
 * command (speed follows throttle and brake, the gear changes only at standstill, a command that stops arriving puts it in its own safe state), so that a
 * round trip through the safety core and back can be seen. It is a toy, not a vehicle model, and not the signal table of vehicle_api.md. */
#pragma once

#include <cstdint>

#include "frame.hpp"

namespace sdv::sim {

constexpr uint8_t kUnitVehicle = 1;
constexpr uint8_t kUnitRemote = 2;
constexpr uint8_t kUnitCore = 3;
constexpr uint8_t kTypeVehicleState = 1;
constexpr uint8_t kTypeVehicleDrive = 2;
constexpr uint8_t kTypeRemoteDemands = 3;
constexpr uint8_t kTypeDriveCommand = 4;
constexpr uint8_t kVehicleStateLength = 11;
constexpr uint8_t kVehicleDriveLength = 7;
constexpr uint8_t kRemoteDemandsLength = 5;
constexpr uint8_t kDriveCommandLength = 5;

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

/* Bits of the flags byte of type 4. */
constexpr uint8_t kFlagHazard = 0x01;
constexpr uint8_t kFlagSafeState = 0x02;

/* Bits of the buttons byte of type 3. */
constexpr uint8_t kButtonHazard = 0x01;
constexpr uint8_t kButtonHorn = 0x02;

/* The frames at time `nowMs` (the sender's milliseconds since it started). The caller sets the counter: one counter per unit, shared by every type that
 * unit sends (the vehicle's type 1 and type 2 frames count together), as link_frame.md defines it. */
sdv::link::Frame vehicleState(uint32_t nowMs);
sdv::link::Frame vehicleDrive(uint32_t nowMs);
sdv::link::Frame remoteDemands(uint32_t nowMs);

/* The payload of type 4. */
struct DriveCommand {
    uint8_t throttlePct = 0;
    uint8_t brakePct = 0;
    int8_t steeringPct = 0;
    uint8_t gear = 'P';
    uint8_t flags = 0;
};

/* Fills a Frame of unit 3, type 4 (the caller sets counter and timestamp), and reads one back (false if the frame is not a drive command). */
sdv::link::Frame driveCommandFrame(const DriveCommand& command);
bool readDriveCommand(const sdv::link::Frame& frame, DriveCommand& command);

/* The closed-loop vehicle. Call command() when a command arrives and state() / drive() whenever a frame is due; both advance the model to `nowMs`. */
class SimVehicle {
public:
    static constexpr uint32_t kCommandTimeoutMs = 500;   // no command for this long: the vehicle brakes by itself with its hazard lights on

    void command(const DriveCommand& command, uint32_t nowMs);
    sdv::link::Frame state(uint32_t nowMs);
    sdv::link::Frame drive(uint32_t nowMs);
    uint16_t speedMmPerS() const { return speedMmPerS_; }
    char gear() const { return static_cast<char>(gear_); }
    bool inOwnSafeState() const { return ownSafeState_; }

private:
    void advance(uint32_t nowMs);

    DriveCommand command_{};
    uint32_t lastCommandMs_ = 0;
    bool haveCommand_ = false;
    bool ownSafeState_ = false;
    uint32_t lastStepMs_ = 0;
    uint16_t speedMmPerS_ = 0;
    uint8_t gear_ = 'P';
};

}  // namespace sdv::sim
