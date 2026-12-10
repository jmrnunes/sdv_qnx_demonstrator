/* Simulated vehicle and remote signals, for developing the safety core, the cluster and the link before the real vehicle and remote exist
 * (docs/architecture/link_frame.md, "Types in use so far"; C++17, no operating system, no heap, so the gateway firmware in its simulation build and the
 * test tool on the Pi use the same code).
 *
 * Speeds, distances and accelerations are full-size, as the real vehicle will send them: it does the scaling itself (and removes gravity from the
 * accelerations before it does).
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
 *               keep the engaged gear), flags (the bits below), rear wheel angle in 0.1 degree, positive left (i16; the vehicle turns
 *               it into a servo position with its own calibration),
 *               state of the stability control (u8), body (u8: lights and horn, bits below), error (u8: kError values below, 0 from the core) 10 bytes
 *   5  vehicle  validity (u8: bit 0 accelerations, bit 1 rates, bit 2 steering angles), acceleration x (forward), y (left), z (up) in cm/s^2 with gravity removed (i16 each),
 *               rate about x, y, z in 0.1 degree/s (i16 each, positive to the left about z), roll (here positive right side down) and pitch (here positive nose up; signs not decided) in 0.1 degree (i16 each), front steering angle as
 *               applied, in 0.1 degree, positive left (i16): the vehicle converts the steering wheel's demand with its own calibration            19 bytes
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
/* The vehicle sends ONE frame, type 1, everything at once: a byte telling which parts are usable, then the state (distances and speed), the motion and the drive state. */
constexpr uint8_t kTypeVehicle = 1;
constexpr uint8_t kTypeRemoteDemands = 3;
constexpr uint8_t kTypeDriveCommand = 4;
constexpr uint8_t kVehicleStateLength = 11;
constexpr uint8_t kVehicleDriveLength = 7;
constexpr uint8_t kRemoteDemandsLength = 6;
constexpr uint8_t kDriveCommandLength = 10;
/* Type 6, from the core's unit, in development builds of the Pi only: a request from the infotainment to run the fault injection on the vehicle set. Payload:
 * what (TestRequest), and a number that changes with every new request, since each is sent several times. */
constexpr uint8_t kTypeTestRequest = 6;
constexpr uint8_t kTestRequestLength = 2;
enum class TestRequest : uint8_t { Stop = 0, Run = 1, Stress = 2 };
constexpr uint8_t kVehicleMotionLength = 19;
constexpr uint8_t kVehicleStateOffset = 1;     // where each part starts in the payload of the vehicle frame
constexpr uint8_t kVehicleMotionOffset = 12;
constexpr uint8_t kVehicleDriveOffset = 31;
constexpr uint8_t kVehicleLength = 38;
constexpr uint8_t kPartState = 0x01;           // bits of the first byte: the part is usable. A part that is not, is zero and the receiver does not take it.
constexpr uint8_t kPartMotion = 0x02;
constexpr uint8_t kPartDrive = 0x04;
constexpr uint8_t kPartsAll = 0x07;
constexpr uint8_t kMotionValid = 0x07;           // accelerations, rates and the front steering angle
constexpr uint8_t kMotionSteeringValid = 0x04;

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
constexpr uint8_t kWarnBattery = 0x08;        // the pack is low
constexpr uint8_t kWarnPowerLimited = 0x10;   // ... and the throttle is capped
constexpr uint8_t kWarnNoDrive = 0x20;        // ... or the motor is no longer driven

/* Bits of the flags byte of type 4. */
constexpr uint8_t kFlagHazard = 0x01;
constexpr uint8_t kFlagSafeState = 0x02;
constexpr uint8_t kFlagEmergencyBraking = 0x04;
constexpr uint8_t kFlagEmergencyUnavailable = 0x08;
constexpr uint8_t kFlagStabilityUnavailable = 0x10;

/* Bits of the buttons byte of type 3. */
constexpr uint8_t kButtonHazard = 0x01;
constexpr uint8_t kButtonHorn = 0x02;
constexpr uint8_t kButtonRally = 0x04;
constexpr uint8_t kButtonJoyUp = 0x08;        // the joystick, momentary: what it does is the safety core's (body_controls.hpp)
constexpr uint8_t kButtonJoyDown = 0x10;
constexpr uint8_t kButtonJoyForward = 0x20;
constexpr uint8_t kButtonJoyBack = 0x40;

/* Bits of the body byte of type 4: lights and horn. */
constexpr uint8_t kBodyLeftIndicator = 0x01;
constexpr uint8_t kBodyRightIndicator = 0x02;
constexpr uint8_t kBodyLowBeam = 0x04;
constexpr uint8_t kBodyHighBeam = 0x08;
constexpr uint8_t kBodyHorn = 0x10;

/* The error byte of type 4 (the last one): what the vehicle is to know about who decided the command. */
constexpr uint8_t kErrorNone = 0;      // the safety core decided it
constexpr uint8_t kErrorCoreOut = 1;   // the safety core is out: the gateway passes on the remote's demands (failsafe, esp32/common/failsafe_relay.hpp)

constexpr uint16_t kNothingThereMm = 0xFFFF;   // a corner distance with nothing within range

/* The frames at time `nowMs` (the sender's milliseconds since it started). The caller sets the counter: one counter per unit, as link_frame.md defines it.
 * The vehicle's three parts are made one by one, each as a frame of its own length with the part's bytes from the start of the payload; vehicleFrame() joins them into
 * the one frame the vehicle sends. */
sdv::link::Frame vehicleState(uint32_t nowMs);
sdv::link::Frame vehicleDrive(uint32_t nowMs);
sdv::link::Frame remoteDemands(uint32_t nowMs);
sdv::link::Frame vehicleMotion(uint32_t nowMs);
/* The vehicle's frame, type 1: `parts` (kPart bits of what is usable) and the three parts after it; a part not named in `parts` is sent as zeros. The time is the state part's. */
sdv::link::Frame vehicleFrame(const sdv::link::Frame& state, const sdv::link::Frame& motion, const sdv::link::Frame& drive, uint8_t parts);

/* The vehicle's conversion of a steering demand (percent of the wheel's travel, positive right) to the equivalent front angle from the calibrated table, in radians, positive to the left. */
float frontRadians(int8_t commandPct);

/* The same table read backwards, for a wheel that is told an angle (the rear): the share of the servo's travel from the middle, -1 to 1, positive to the left, that puts the
 * wheels at `angleDeg` (positive left). Beyond the table's ends it stays at the end. */
float steeringShare(float angleDeg);

/* The payload of type 5 in physical units (full-size; gravity removed). */
struct Motion {
    float axMps2 = 0.0F;
    float ayMps2 = 0.0F;
    float azMps2 = 0.0F;
    float rollRateRadps = 0.0F;
    float pitchRateRadps = 0.0F;
    float yawRateRadps = 0.0F;
    float rollRad = 0.0F;
    float pitchRad = 0.0F;
    float frontSteerRad = 0.0F;   // as applied, positive left
    uint8_t validity = kMotionValid;
};
sdv::link::Frame motionFrame(const Motion& motion, uint32_t nowMs);

/* The payload of type 4. */
struct DriveCommand {
    uint8_t throttlePct = 0;
    uint8_t brakePct = 0;
    int8_t steeringPct = 0;
    uint8_t gear = 'P';
    uint8_t flags = 0;
    int16_t rearAngleDeciDeg = 0;
    uint8_t assistState = 0;
    uint8_t body = 0;
    uint8_t errorCode = 0;   // kErrorNone, or why the command is not the safety core's own (kError values)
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
    /* What the motion sensor would read: a vehicle that follows its steering without sliding (kinematic bicycle model, the calibrated wheelbase and steering
     * table, with the steering's response, the rear wheels the core has set included), and a little noise, with the front steering angle the vehicle has applied.
     * Roll and pitch come from a made-up body that leans on its springs under those accelerations, for the attitude screen. */
    Motion motion(uint32_t nowMs);
    float frontRad() const { return frontRad_; }   // the front wheels as they are, positive to the left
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

    float frontRad_ = 0.0F;   // as the wheels are
    float rearRad_ = 0.0F;
    float rollRad_ = 0.0F;    // the body's lean
    float pitchRad_ = 0.0F;
    uint32_t motionMs_ = 0;
    uint16_t motionSpeedMmPerS_ = 0;
    uint32_t motionCount_ = 0;
};

}  // namespace sdv::sim
