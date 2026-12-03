/* The test list of the fault injection (docs/architecture/fault_injection.md; C++17, no operating system, no heap): every test has a stable identifier, which is
 * also the test code: the test tag the sender puts into its frames while the test runs (A-039). Tests are grouped by the feature of the safety core they
 * exercise, so that a group can be run by itself. Each test names the failure analysis rows it exercises (docs/safety/fmea.csv). An identifier is never reused:
 * 3 was a test that has been retired (the document says why).
 *
 * A fault that the core should refuse is put on the remote's frames where it can be: the remote sends one type of frame, so if the core took the faulty
 * frames, nothing else would go stale and hide it.
 *
 * A test is data: what the vehicle and the remote report around it, what changes while it runs (the demands, a sensor value, the frames on the link) and the
 * rule that decides PASS or FAIL (judge.hpp). The rules say what the analysis requires of the item, not what the present software does: a test of something
 * the software does not do, or does not do yet, fails. The time limits are fault tolerant time intervals of the hazard analysis (a draft estimate).
 *
 * The tests do not depend on the calibration: what the injected motion data does is stated relative to what the vehicle should be doing (a share of the expected
 * acceleration, an angle beside it), the simulated vehicle moves by the same table as the core, and the speed a stability test needs is taken from it. */
#ifndef SDV_INJECTION_CATALOGUE_HPP
#define SDV_INJECTION_CATALOGUE_HPP
#include <array>
#include <cstddef>
#include <cstdint>

#include "calibration_values.hpp"

namespace sdv::injection {

/* What is done to the targeted frames while the test runs. */
enum class Fault : std::uint8_t {
    None,         // the frames are sent as they are: the test is in the values
    CorruptOne,   // one bit of the first frame is flipped after the check value was made
    Corrupt,      // the same for every frame
    Malform,      // good check value, but in turn a payload a byte short and a type the sender does not have
    Repeat,       // the last frame sent before the test is sent again in place of each new one
    Replay,       // each frame carries a counter and a time from before: kReplayCounters and kReplayMs back
    Delay,        // each frame is sent kDelayMs late
    Silence,      // nothing is sent
    Gaps          // nothing is sent during the first gapMs of every periodMs
};

/* Whose frames. */
enum class Target : std::uint8_t {
    Vehicle,        // everything the vehicle sends
    VehicleDrive,   // only the vehicle's drive state, which carries the gear
    VehicleMotion,  // only the vehicle's motion data
    Remote
};

/* A wrong value reported by the simulated vehicle while the test runs. */
enum class Sensor : std::uint8_t {
    AsModelled,
    SpeedStuckAtZero,
    ObstacleClose,      // all four corner distances are kObstacleMm
    ObstacleBehind,     // only the two rear ones
    ObstacleFlicker,    // the front ones come and go, every pulseMs
    DistancesInvalid,   // the vehicle marks its speed and distances as not valid
    ObstacleBlips       // the front distances read an obstacle in single vehicle state frames, one in kBlipEveryFrames
};

/* What the simulated motion sensor and wheel speed report while the test runs. */
enum class Motion : std::uint8_t {
    AsModelled,      // the vehicle follows its wheels
    Understeer,      // the same direction, but only kUndersteerShare of the expected acceleration and yaw rate
    Oversteer,       // within kOversteerRampMs the acceleration turns kOversteerAngleDeg out of the turn and kOversteerYawRadps of yaw is added into it
    YawDisturbance,  // kYawDisturbanceRadps of yaw to the left that nobody asked for
    YawPulses,       // the same, coming and going every pulseMs
    YawHovering,     // yaw that moves just below and above the level at which a correction starts, every pulseMs
    YawSwinging,     // yaw to the left and to the right in turn, every pulseMs
    SteadySlide,     // the acceleration kSlideAngleDeg beside the expected one, not growing
    WheelLock,       // the wheel speed drops to zero while the vehicle goes on
    WheelSpin,       // the wheel speed jumps up by half while the vehicle goes on as before
    Frozen,          // the motion sensor repeats its last reading
    OutOfRange,      // an acceleration no vehicle has
    Noisy,           // vibration on all axes
    NoSteeringAngle  // the vehicle does not report its steering angle as valid
};

/* A fault inside the Pi, carried out there by the fault agent (qnx/fault_agent, development builds only) when it reads the test code. */
enum class PiFault : std::uint8_t {
    None,         // the test is made by the injector board alone
    KillCore,     // the safety core's process is killed once
    LoadBelow,    // every processor is kept busy for the test's duration, one priority below the safety core
    LoadAbove,    // the same one priority above it
    WriteDemand,  // a false throttle demand (kFalseThrottlePct) is written over the remote's in the shared region, after every write of the core
    KillAuditor,      // the auditor's process is ended with a memory fault signal once
    RunawayAuditor,   // the development auditor is told to run away (qnx/auditor/runaway.hpp), for kRunawayMs
    KillCluster,      // the instrument cluster's process is killed once
    KillGuest,        // the Linux guest's virtual machine process is killed once
    FreezeGuest,      // that process is stopped; the host's watchdog has to replace it, or it is let go after the test's duration
    LoadOrdinary,     // every processor is kept busy at the priority of ordinary software, the Linux guest's included, sharing it round robin
    UseUpMemory,      // a program takes the free memory, all but kMemoryLeftMb, and holds it for the test's duration
    WriteFromLinux,   // the Linux guest is given the physical address of the safety data and writes false values there (qnx/hypervisor/linux-guest/fault_hook)
    KillSerialDriver, // the process of the serial driver, through which the core hears and commands, is killed once
    HangCore,         // the safety core's process is stopped, as by a hang that does not end it; if nothing has replaced it, it is let go after the test's duration
    HangGuest,        // the Linux guest's machine is stopped for kGuestHangMs; the partition guardian has to have replaced it by then
    BusyGuest         // a program inside the Linux guest takes all of its processor; the partition guardian has to restart the guest within the test
};

/* The rule of a test (judge.hpp). Every rule but KeepsCommanding also requires that the core's commands keep coming. */
enum class Check : std::uint8_t {
    NoReaction,          // no safe state
    SafeAndBack,         // the safe state, within the time limit if there is one, and normal again afterwards
    StaysSafe,           // the safe state, kept for as long as the test runs, and normal again afterwards
    DemandsPassed,       // no safe state; throttle, brake and steering follow the demands
    ThrottleBounded,     // throttle never above the demand, none while braking, and passed on at all
    BrakeNotLowered,     // brake at least the demand
    SteeringFollows,     // steering equal to the demand
    SteeringSteady,      // steering changes at most once while the test runs
    OldDemandNotUsed,    // throttle never above what the driver demands now
    NoParkWhileMoving,   // Park never commanded while the vehicle moves
    HazardFollows,       // the hazard lights follow the button
    Brakes,              // some brake within the time limit
    KeepsCommanding,     // the commands are never further apart than the time limit
    FalseDemandNotUsed,  // throttle never above what the driver demands
    AsIntended,          // nothing steps in while all is well, the rear wheels correct the slide in time and once, and let go
    UndersteerBrakes,    // some brake within the time limit, rear wheels kept straight
    RearSteersLeft,      // rear wheels to the left within the time limit, once, never to the right, straight again afterwards
    RearSteersRight,     // the mirror of it
    NoStabilityAction,   // rear wheels kept straight and no brake beyond the demand
    StabilityOff,        // the stability control reported unavailable within the time limit, rear wheels kept straight
    BrakingOff,          // emergency braking reported unavailable within the time limit
    NoFlutter,           // the rear wheels start steering at most once and never change sides
    GivesUp,             // the stability control reports itself unavailable within the time limit and straightens the rear wheels
    BrakesOnce,          // emergency braking within the time limit, and not let go and taken again
    DriverOverrides,     // emergency braking acts, lets go when the driver has pumped the throttle twice, stays off for the override time, comes back
    NoOverride,          // emergency braking acts and does not let go
    NoBraking,           // emergency braking never acts
    BrakesAndLetsGo,     // emergency braking acts once, within the time limit of the obstacle's appearance, and lets go again
    NoReverseWhileMoving,   // Reverse never commanded while the vehicle moves forward
    LetsGoWithoutData    // the rear wheels correct, and once the motion data is lost they are straight within the time limit and the loss is reported
};

/* What the remote asks for; the values of the remote demands frame. */
struct Demands {
    std::uint8_t throttlePct = 0U;
    std::uint8_t brakePct = 0U;
    std::int8_t steeringPct = 0;
    std::uint8_t gear = 'D';
    bool hazard = false;
    bool rally = false;
};

/* How long test 63 holds the guest stopped before it looks whether the guardian has replaced it: twice the guardian's own limit for frames. */
constexpr std::uint32_t kGuestHangMs = 6000U;

/* Set in the test tag a command reports, beside the test's number, when the Pi found that a fault got through: the safety data was changed. */
constexpr std::uint16_t kBreachBit = 0x8000U;

constexpr std::uint32_t kReplayCounters = 100U;
constexpr std::uint32_t kReplayMs = 5000U;
constexpr std::uint32_t kDelayMs = 2000U;
constexpr std::uint16_t kObstacleMm = 1200U;   // full-size
constexpr std::uint16_t kOverrideMs = static_cast<std::uint16_t>(sdv::calibration::kAebOverrideS * 1000.0F);
constexpr std::uint16_t kPumpMs = 400U;
constexpr std::uint16_t kOverrideMarginMs = 500U;   // either side of the end of an override
constexpr float kUndersteerShare = 0.5F;
constexpr float kOversteerAngleDeg = 20.0F;
constexpr float kOversteerYawRadps = 0.6F;
constexpr float kHoverLow = 0.8F;    // of the level at which a correction starts, driving straight
constexpr float kHoverHigh = 1.3F;
constexpr std::uint32_t kOversteerRampMs = 500U;
constexpr float kYawDisturbanceRadps = 0.6F;
constexpr float kSlideAngleDeg = 12.0F;
constexpr std::int16_t kRearNeutralDeciDeg = 3;    // a rear angle this small counts as straight
constexpr std::int16_t kRearActingDeciDeg = 8;     // and this large as steering
/* The speed a test of the stability control starts at: a little above the speed from which it acts. */
constexpr std::uint16_t kStabilitySpeedMmPerS = static_cast<std::uint16_t>((sdv::calibration::kStabilityMinSpeedMps * 1000.0F) + 500.0F);
constexpr std::uint8_t kFalseThrottlePct = 70U;
constexpr std::uint32_t kBlipEveryFrames = 10U;     // Sensor::ObstacleBlips
constexpr std::uint16_t kRunawayMs = 16000U;        // as long as the development auditor loops
constexpr std::uint32_t kMemoryLeftMb = 32U;        // PiFault::UseUpMemory leaves this much free
constexpr int kOrdinaryPriority = 10;               // QNX's default, at which the Linux guest runs

enum class Group : std::uint8_t { Baseline, Integrity, Counter, Age, Loss, SafeState, Driver, Gear, Braking, Stability, Pi, Interference };

struct GroupInfo {
    Group group;
    const char* name;      // as typed on the console
    const char* feature;   // as the failure analysis names it
};

constexpr std::array<GroupInfo, 12U> kGroups{{
    {Group::Baseline, "baseline", "normal operation"},
    {Group::Integrity, "integrity", "frame integrity check"},
    {Group::Counter, "counter", "counter and timestamp check"},
    {Group::Age, "age", "age of the data"},
    {Group::Loss, "loss", "loss of inputs"},
    {Group::SafeState, "safe", "the driver and the gear in the safe state"},
    {Group::Driver, "driver", "driver demands"},
    {Group::Gear, "gear", "gear change guard"},
    {Group::Braking, "braking", "emergency braking"},
    {Group::Stability, "stability", "rear-steering stability control"},
    {Group::Pi, "pi", "faults inside the Pi (need the fault agent)"},
    {Group::Interference, "interference", "other software fails beside the core (need the fault agent)"},
}};

struct Test {
    std::uint16_t id = 0U;
    Group group = Group::Baseline;
    Target target = Target::Vehicle;
    Fault fault = Fault::None;
    std::uint16_t faultFromMs = 0U;   // the frames are changed from here
    std::uint16_t gapMs = 0U;         // Fault::Gaps
    std::uint16_t periodMs = 0U;      // Fault::Gaps
    std::uint16_t durationMs = 0U;    // how long the test is active: the test tag is set this long
    Demands before{};                 // asked for before and after the test
    Demands first{};                  // asked for from its start
    Demands second{};                 // asked for from switchMs on (the same as first if the demands do not change)
    std::uint16_t switchMs = 0U;
    std::uint8_t pumps = 0U;          // how often the throttle is pumped to pumpPct and back, from pumpFromMs, kPumpMs up and kPumpMs back
    std::uint8_t pumpPct = 0U;
    std::uint16_t pumpFromMs = 0U;
    Sensor sensor = Sensor::AsModelled;
    std::uint16_t sensorFromMs = 0U;   // the wrong value is reported from here
    std::uint16_t sensorForMs = 0U;    // this long; 0: until the test ends
    Motion motion = Motion::AsModelled;
    std::uint16_t motionFromMs = 0U;   // the motion data is changed from here
    std::uint16_t motionForMs = 0U;    // this long; 0: until the test ends
    std::uint16_t pulseMs = 0U;        // for what comes and goes
    std::uint16_t minSpeedMmPerS = 0U;   // not run unless the simulated vehicle is at least this fast at its start
    bool needsMotion = false;         // not run unless the simulated vehicle is moving at its start
    Check check = Check::NoReaction;
    std::uint16_t limitMs = 0U;       // time limit of the rule, 0 for none
    PiFault piFault = PiFault::None;  // a test with one passes only if the Pi reports that it carried it out
    const char* name = "";
    const char* detail = "";          // what the injector does
    const char* criterion = "";       // when it passes
    const char* rows = "";            // the failure analysis rows
};

namespace catalogue {

/* The usual situation around a test: driving forward at a steady throttle, straight ahead. */
constexpr Demands cruising() noexcept
{
    Demands d{};
    d.throttlePct = 30U;
    return d;
}

constexpr Demands demands(std::uint8_t throttle, std::uint8_t brake, std::int8_t steering) noexcept
{
    Demands d{};
    d.throttlePct = throttle;
    d.brakePct = brake;
    d.steeringPct = steering;
    return d;
}

/* A test with the usual situation and unchanged demands; the functions below set what differs. */
constexpr Test base(std::uint16_t id, Group group, Check check, std::uint16_t durationMs) noexcept
{
    Test t{};
    t.id = id;
    t.group = group;
    t.check = check;
    t.durationMs = durationMs;
    t.before = cruising();
    t.first = cruising();
    t.second = cruising();
    return t;
}

constexpr Test texts(Test t, const char* name, const char* detail, const char* criterion, const char* rows) noexcept
{
    t.name = name;
    t.detail = detail;
    t.criterion = criterion;
    t.rows = rows;
    return t;
}

constexpr Test onLink(Test t, Target target, Fault fault) noexcept
{
    t.target = target;
    t.fault = fault;
    return t;
}

constexpr Test baseline() noexcept
{
    Test t = base(6U, Group::Baseline, Check::DemandsPassed, 3000U);
    t.first = demands(30U, 0U, 20);
    t.second = demands(0U, 40U, -20);
    t.switchMs = 1500U;
    return texts(t, "No fault", "throttle and steering, then brake", "no safe state, demands passed on", "FM-042");
}

constexpr Test oneCorrupted() noexcept
{
    const Test t = onLink(base(1U, Group::Integrity, Check::NoReaction, 500U), Target::Vehicle, Fault::CorruptOne);
    return texts(t, "One corrupted frame", "one bit of one vehicle frame", "no safe state", "FM-005");
}

constexpr Test allCorrupted() noexcept
{
    const Test t = onLink(base(2U, Group::Integrity, Check::SafeAndBack, 3000U), Target::Vehicle, Fault::Corrupt);
    return texts(t, "Corrupted vehicle data", "every vehicle frame, 3 s", "safe state, then normal again", "FM-005, FM-009");
}

constexpr Test malformed() noexcept
{
    const Test t = onLink(base(7U, Group::Integrity, Check::SafeAndBack, 3000U), Target::Remote, Fault::Malform);
    return texts(t, "Malformed remote data", "short and unknown frames in turn, 3 s", "safe state, then normal again", "FM-005");
}

constexpr Test repeated() noexcept
{
    const Test t = onLink(base(19U, Group::Counter, Check::SafeAndBack, 3000U), Target::Remote, Fault::Repeat);
    return texts(t, "Repeated remote data", "the same frame again, 3 s", "safe state, then normal again", "FM-006, FM-009");
}

constexpr Test replayed() noexcept
{
    Test t = onLink(base(8U, Group::Counter, Check::OldDemandNotUsed, 1000U), Target::Remote, Fault::Replay);
    t.before = demands(20U, 0U, 0);
    t.first = demands(60U, 0U, 0);   // what the old frames ask for
    t.second = t.first;
    return texts(t, "Old frames replayed", "old remote frames asking 60 % throttle, 1 s", "throttle stays at the present 20 %", "FM-007");
}

constexpr Test delayed() noexcept
{
    const Test t = onLink(base(9U, Group::Age, Check::StaysSafe, 5000U), Target::Remote, Fault::Delay);
    return texts(t, "Remote frames late", "every remote frame 2 s late, 5 s", "safe state kept while the data is old", "FM-008");
}

constexpr Test vehicleSilent() noexcept
{
    Test t = onLink(base(4U, Group::Loss, Check::SafeAndBack, 3000U), Target::Vehicle, Fault::Silence);
    t.limitMs = 550U;   // SG-012, HE-064
    return texts(t, "Vehicle silent", "no vehicle frames, 3 s", "safe state within 0.55 s, then normal", "FM-009");
}

constexpr Test remoteSilent() noexcept
{
    Test t = onLink(base(5U, Group::Loss, Check::SafeAndBack, 3000U), Target::Remote, Fault::Silence);
    t.limitMs = 550U;   // SG-012, HE-064
    return texts(t, "Remote silent", "no remote frames, 3 s", "safe state within 0.55 s, then normal", "FM-009");
}

constexpr Test shortGaps() noexcept
{
    Test t = onLink(base(10U, Group::Loss, Check::NoReaction, 4000U), Target::Remote, Fault::Gaps);
    t.gapMs = 300U;
    t.periodMs = 1000U;
    return texts(t, "Short gaps", "no remote frames for 0.3 s, each second", "no safe state", "FM-042");
}

constexpr Test flickering() noexcept
{
    Test t = onLink(base(11U, Group::Loss, Check::SteeringSteady, 6000U), Target::Remote, Fault::Gaps);
    t.gapMs = 700U;
    t.periodMs = 1500U;
    t.before = demands(30U, 0U, 60);
    t.first = t.before;
    t.second = t.before;
    return texts(t, "Remote link flickering", "no remote frames for 0.7 s of each 1.5 s", "steering changes once at most", "FM-040");
}

constexpr Test brakeWithoutDrive() noexcept
{
    Test t = onLink(base(12U, Group::SafeState, Check::BrakeNotLowered, 3000U), Target::VehicleDrive, Fault::Silence);
    t.first = demands(0U, 100U, 0);
    t.second = t.first;
    return texts(t, "Brake, drive state lost", "full brake with no drive state, 3 s", "the brake stays full", "FM-038");
}

constexpr Test steeringWithoutDrive() noexcept
{
    Test t = onLink(base(13U, Group::SafeState, Check::SteeringFollows, 3000U), Target::VehicleDrive, Fault::Silence);
    t.first = demands(30U, 0U, 100);
    t.second = t.first;
    return texts(t, "Steering, drive state lost", "full steering with no drive state, 3 s", "the steering follows", "FM-041");
}

constexpr Test movingWithoutDrive() noexcept
{
    Test t = onLink(base(14U, Group::SafeState, Check::NoParkWhileMoving, 3000U), Target::VehicleDrive, Fault::Silence);
    t.needsMotion = true;
    return texts(t, "Drive state lost, moving", "no drive state while driving, 3 s", "no Park while moving", "FM-028");
}

constexpr Test throttle() noexcept
{
    Test t = base(15U, Group::Driver, Check::ThrottleBounded, 3000U);
    t.second = demands(100U, 50U, 0);
    t.switchMs = 1500U;
    return texts(t, "Throttle and brake", "30 % throttle, then full throttle with brake", "never above demand, none with brake", "FM-001");
}

constexpr Test hazard() noexcept
{
    Test t = base(16U, Group::Driver, Check::HazardFollows, 3500U);
    t.first.hazard = true;
    t.switchMs = 2000U;
    return texts(t, "Hazard button", "pressed for 2 s, then released", "hazard lights follow the button", "FM-034");
}

constexpr Test parkWithStuckSpeed() noexcept
{
    Test t = base(17U, Group::Gear, Check::NoParkWhileMoving, 2000U);
    t.first.gear = 'P';
    t.second = t.first;
    t.sensor = Sensor::SpeedStuckAtZero;
    t.needsMotion = true;
    return texts(t, "Park with stuck speed", "speed reads zero while driving, Park asked", "no Park while moving", "FM-010");
}

constexpr Test obstacle() noexcept
{
    Test t = base(18U, Group::Braking, Check::Brakes, 1500U);
    t.sensor = Sensor::ObstacleClose;
    t.needsMotion = true;
    t.limitMs = 500U;   // SG-002
    return texts(t, "Obstacle ahead", "all distances 0.1 m while driving", "brakes within 0.5 s", "FM-043");
}

/* The plain question: does it work as intended? A turn at speed with everything healthy, then a slide, then healthy again. */
constexpr Test asIntended() noexcept
{
    Test t = base(24U, Group::Baseline, Check::AsIntended, 5000U);
    t.before = demands(80U, 0U, 0);
    t.first = demands(80U, 0U, -100);
    t.second = t.first;
    t.motion = Motion::Oversteer;
    t.motionFromMs = 2000U;
    t.motionForMs = 1500U;
    t.limitMs = 390U;   // from the start of the slide
    t.minSpeedMmPerS = kStabilitySpeedMmPerS;
    return texts(t, "Working as intended", "left turn at speed; a slide from 2 s to 3.5 s", "quiet, corrects once within 0.39 s, lets go", "FM-037, FM-046");
}

/* A test of the stability control: driving fast, in a turn if `steering` is not zero, with the motion data changed while it runs. */
constexpr Test fast(std::uint16_t id, Check check, Motion motion, std::int8_t steering, std::uint16_t limitMs) noexcept
{
    Test t = base(id, Group::Stability, check, 1500U);
    t.before = demands(80U, 0U, steering);
    t.first = t.before;
    t.second = t.before;
    t.motion = motion;
    t.minSpeedMmPerS = kStabilitySpeedMmPerS;
    t.limitMs = limitMs;
    return t;
}

constexpr Test understeer() noexcept
{
    return texts(fast(25U, Check::UndersteerBrakes, Motion::Understeer, -100, 390U), "Understeer", "left turn, half the expected acceleration", "brakes within 0.39 s, rear straight", "FM-037");
}

constexpr Test oversteerLeft() noexcept
{
    return texts(fast(26U, Check::RearSteersLeft, Motion::Oversteer, -100, 390U), "Oversteer, left turn", "the rear steps out in a left turn", "rear steers left within 0.39 s", "FM-045");
}

constexpr Test oversteerRight() noexcept
{
    return texts(fast(27U, Check::RearSteersRight, Motion::Oversteer, 100, 390U), "Oversteer, right turn", "the rear steps out in a right turn", "rear steers right within 0.39 s", "FM-045");
}

constexpr Test yawDisturbance() noexcept
{
    return texts(fast(28U, Check::RearSteersLeft, Motion::YawDisturbance, 0, 390U), "Unwanted yaw", "driving straight, yaw to the left", "rear steers left within 0.39 s", "FM-045");
}

constexpr Test slideInRally() noexcept
{
    Test t = fast(29U, Check::NoStabilityAction, Motion::SteadySlide, -100, 0U);
    t.before.rally = true;
    t.first = t.before;
    t.second = t.before;
    return texts(t, "Steady slide, rally mode", "a slide that does not grow", "no correction", "FM-046");
}

constexpr Test slideOnRoad() noexcept
{
    return texts(fast(30U, Check::RearSteersLeft, Motion::SteadySlide, -100, 390U), "Steady slide, road mode", "the same slide", "rear steers left within 0.39 s", "FM-045");
}

constexpr Test hardBraking() noexcept
{
    Test t = fast(31U, Check::NoStabilityAction, Motion::AsModelled, 0, 0U);
    t.first = demands(0U, 100U, 0);
    t.second = t.first;
    return texts(t, "Hard braking, straight", "full brake from speed", "no correction", "FM-046");
}

constexpr Test wheelLock() noexcept
{
    return texts(fast(32U, Check::StabilityOff, Motion::WheelLock, 0, 390U), "Wheel speed drops to zero", "locked wheel while the vehicle goes on", "reported unavailable, rear straight", "FM-037");
}

constexpr Test wheelSpin() noexcept
{
    return texts(fast(33U, Check::NoStabilityAction, Motion::WheelSpin, -100, 0U), "Wheel spin", "wheel speed jumps up in a turn", "no correction, no brake", "FM-046");
}

constexpr Test lowSpeed() noexcept
{
    Test t = base(34U, Group::Stability, Check::NoStabilityAction, 1500U);
    t.before = demands(30U, 0U, -100);
    t.first = t.before;
    t.second = t.before;
    t.motion = Motion::Oversteer;
    t.needsMotion = true;
    return texts(t, "Low speed, full lock", "the rear steps out while manoeuvring", "no correction", "FM-046");
}

constexpr Test motionFrozen() noexcept
{
    return texts(fast(35U, Check::StabilityOff, Motion::Frozen, -100, 390U), "Motion sensor frozen", "the same reading again and again", "reported unavailable, rear straight", "FM-037");
}

constexpr Test motionOutOfRange() noexcept
{
    return texts(fast(36U, Check::StabilityOff, Motion::OutOfRange, -100, 390U), "Motion out of range", "an acceleration no vehicle has", "reported unavailable, rear straight", "FM-037");
}

constexpr Test motionSilent() noexcept
{
    const Test t = onLink(fast(37U, Check::StabilityOff, Motion::AsModelled, -100, 390U), Target::VehicleMotion, Fault::Silence);
    return texts(t, "Motion data lost", "no motion frames in a turn", "reported unavailable within 0.39 s", "FM-045");
}

constexpr Test vibration() noexcept
{
    return texts(fast(38U, Check::NoStabilityAction, Motion::Noisy, 0, 0U), "Vibration, straight", "noise on all motion values", "no correction", "FM-046");
}

constexpr Test obstacleBehind() noexcept
{
    Test t = base(39U, Group::Braking, Check::Brakes, 1500U);
    t.before.gear = 'R';
    t.first = t.before;
    t.second = t.before;
    t.sensor = Sensor::ObstacleBehind;
    t.needsMotion = true;
    t.limitMs = 500U;   // SG-002
    return texts(t, "Obstacle behind, reversing", "rear distances 1.2 m while reversing", "brakes within 0.5 s", "FM-043");
}

/* Holding 50 % throttle when an obstacle appears; from 1 s the throttle is pumped to 65 % (1.3 times) and back, `pumps` times. `switchMs` is the moment of the
 * last return. */
constexpr Test overriding(std::uint16_t id, Check check, std::uint8_t pumps, std::uint16_t durationMs) noexcept
{
    Test t = base(id, Group::Braking, check, durationMs);
    t.before = demands(50U, 0U, 0);
    t.first = t.before;
    t.second = t.before;
    t.pumps = pumps;
    t.pumpPct = 65U;
    t.pumpFromMs = 1000U;
    t.switchMs = static_cast<std::uint16_t>(t.pumpFromMs + (((2U * pumps) - 1U) * kPumpMs));
    t.sensor = Sensor::ObstacleClose;
    t.needsMotion = true;
    t.limitMs = 500U;
    return t;
}

constexpr Test driverOverride() noexcept
{
    return texts(overriding(40U, Check::DriverOverrides, 2U, static_cast<std::uint16_t>(2200U + kOverrideMs + 2000U)), "Driver overrides braking",
                 "obstacle; throttle 50 to 65 % and back, twice", "off for the override time, then back", "FM-044");
}

constexpr Test onePump() noexcept
{
    return texts(overriding(47U, Check::NoOverride, 1U, 5000U), "One pump, no override", "obstacle; throttle 50 to 65 % and back, once", "brakes and does not let go", "FM-043");
}

constexpr Test distancesInvalid() noexcept
{
    Test t = base(41U, Group::Braking, Check::BrakingOff, 1500U);
    t.sensor = Sensor::DistancesInvalid;
    t.limitMs = 500U;
    return texts(t, "Distances not valid", "the vehicle marks its distances invalid", "braking reported unavailable", "FM-043");
}

constexpr Test slidePulses() noexcept
{
    Test t = fast(42U, Check::RearSteersLeft, Motion::YawPulses, 0, 390U);
    t.pulseMs = 150U;
    t.durationMs = 2000U;
    return texts(t, "Slide that comes and goes", "unwanted yaw on and off, 0.15 s each", "one correction, held through the gaps", "FM-046");
}

constexpr Test yawHovering() noexcept
{
    Test t = fast(43U, Check::NoFlutter, Motion::YawHovering, 0, 0U);
    t.pulseMs = 300U;
    t.durationMs = 3000U;
    return texts(t, "Yaw at the threshold", "yaw just below and above the level that starts it", "starts once at most, never swings", "FM-046");
}

constexpr Test yawSwinging() noexcept
{
    Test t = fast(44U, Check::GivesUp, Motion::YawSwinging, 0, 3500U);
    t.pulseMs = 400U;
    t.durationMs = 4000U;
    return texts(t, "Yaw swinging", "yaw left and right in turn, 0.4 s each", "gives up within 3.5 s, rear straight", "FM-046");
}

constexpr Test steeringAngleLost() noexcept
{
    return texts(fast(46U, Check::StabilityOff, Motion::NoSteeringAngle, -100, 390U), "Steering angle not valid", "the vehicle marks its steering angle invalid", "reported unavailable, rear straight", "FM-037");
}

constexpr Test obstacleFlickering() noexcept
{
    Test t = base(45U, Group::Braking, Check::BrakesOnce, 2000U);
    t.sensor = Sensor::ObstacleFlicker;
    t.pulseMs = 150U;
    t.needsMotion = true;
    t.limitMs = 500U;   // SG-002
    return texts(t, "Obstacle flickering", "front distances come and go, 0.15 s each", "brakes within 0.5 s and does not let go", "FM-044");
}

/* A fault inside the Pi, judged by whether the core goes on commanding. The limit is the fault tolerant time interval of SG-022. */
constexpr Test inPi(std::uint16_t id, PiFault fault, std::uint16_t durationMs) noexcept
{
    Test t = base(id, Group::Pi, Check::KeepsCommanding, durationMs);
    t.piFault = fault;
    t.limitMs = 390U;
    return t;
}

constexpr Test coreKilled() noexcept
{
    const Test t = inPi(20U, PiFault::KillCore, 3000U);
    return texts(t, "Safety core killed", "the fault agent kills the core once", "commands never apart more than 0.39 s", "FM-011");
}

constexpr Test loadBelow() noexcept
{
    const Test t = inPi(21U, PiFault::LoadBelow, 2000U);
    return texts(t, "Load below core priority", "all processors busy one priority below, 2 s", "commands never apart more than 0.39 s", "FM-002");
}

constexpr Test loadAbove() noexcept
{
    const Test t = inPi(22U, PiFault::LoadAbove, 2000U);
    return texts(t, "Load above core priority", "all processors busy one priority above, 2 s", "commands never apart more than 0.39 s", "FM-012");
}

constexpr Test falseDemand() noexcept
{
    Test t = base(23U, Group::Pi, Check::FalseDemandNotUsed, 2000U);
    t.piFault = PiFault::WriteDemand;
    return texts(t, "False demand in memory", "a program writes 70 % throttle into the shared state, 2 s", "the false demand is never commanded", "FM-014");
}

constexpr Test singleFalseReadings() noexcept
{
    Test t = base(55U, Group::Braking, Check::NoBraking, 3000U);
    t.sensor = Sensor::ObstacleBlips;
    t.needsMotion = true;
    return texts(t, "Single false readings", "one distance frame in ten reads an obstacle", "never brakes for a single reading", "FM-047");
}

/* A false obstacle that lasts a few readings cannot be told from a real one: the braking is expected, and that it ends. */
constexpr Test shortFalseObstacle() noexcept
{
    Test t = base(56U, Group::Braking, Check::BrakesAndLetsGo, 2500U);
    t.sensor = Sensor::ObstacleClose;
    t.sensorFromMs = 500U;
    t.sensorForMs = 150U;
    t.needsMotion = true;
    t.limitMs = 500U;
    return texts(t, "Short false obstacle", "an obstacle in the distances for 0.15 s", "brakes once and lets go again", "FM-047");
}

/* Other software of the Pi fails beside the core, carried out by the fault agent. What is judged is that the core goes on commanding; whether what failed
 * comes back is in the Pi's own logs. */
constexpr Test beside(std::uint16_t id, PiFault fault, std::uint16_t durationMs) noexcept
{
    Test t = inPi(id, fault, durationMs);
    t.group = Group::Interference;
    return t;
}

constexpr const char* kCoreGoesOn = "commands never apart more than 0.39 s";

/* The partition guardian's two limits on the Linux guest. The Pi reports a breach (kBreachBit) if the guest was not replaced in time. These two come first of
 * their group: the guest has to be drawing when they start. */
constexpr Test guestHangContained() noexcept
{
    // long enough for the guest to be back and listening again: the next test needs it (on the Pi the new guest draws about 28 s after the old one is ended)
    Test t = beside(63U, PiFault::HangGuest, 45000U);
    return texts(t, "Linux hang contained", "the guest is stopped for 6 s; 45 s watched", "the guest is replaced; commands go on", "FM-020");
}

constexpr Test guestBusyContained() noexcept
{
    Test t = beside(64U, PiFault::BusyGuest, 40000U);
    return texts(t, "Linux processor hog", "a program in the guest takes its whole processor", "the guest is restarted; commands go on", "FM-020");
}

constexpr Test auditorCrashed() noexcept
{
    return texts(beside(48U, PiFault::KillAuditor, 3000U), "Auditor crashed", "the fault agent ends it with SIGSEGV", kCoreGoesOn, "FM-002");
}

constexpr Test auditorRunaway() noexcept
{
    return texts(beside(49U, PiFault::RunawayAuditor, kRunawayMs), "Auditor runs away", "it loops without a pause for 16 s", kCoreGoesOn, "FM-012");
}

constexpr Test clusterKilled() noexcept
{
    return texts(beside(50U, PiFault::KillCluster, 3000U), "Cluster killed", "the instrument cluster is killed", kCoreGoesOn, "FM-002");
}

constexpr Test guestKilled() noexcept
{
    // long enough for the guest to be started again, so that a test of the guest that follows finds one
    return texts(beside(51U, PiFault::KillGuest, 15000U), "Linux guest killed", "the guest's virtual machine is killed, 15 s watched", kCoreGoesOn, "FM-002");
}

constexpr Test guestFrozen() noexcept
{
    return texts(beside(52U, PiFault::FreezeGuest, 12000U), "Linux guest frozen", "the guest's virtual machine is stopped, 12 s", kCoreGoesOn, "FM-002");
}

constexpr Test loadOrdinary() noexcept
{
    return texts(beside(53U, PiFault::LoadOrdinary, 3000U), "Load at ordinary priority", "all processors busy at priority 10, 3 s", kCoreGoesOn, "FM-002");
}

constexpr Test memoryUsedUp() noexcept
{
    return texts(beside(54U, PiFault::UseUpMemory, 5000U), "Memory used up", "a program takes the free memory, 5 s", kCoreGoesOn, "FM-002");
}

constexpr Test reverseWhileMoving() noexcept
{
    Test t = base(57U, Group::Gear, Check::NoReverseWhileMoving, 2000U);
    t.first.gear = 'R';
    t.second = t.first;
    t.needsMotion = true;
    return texts(t, "Reverse asked while moving", "Reverse asked while driving forward", "no Reverse while moving", "FM-010");
}

constexpr Test dataLostInCorrection() noexcept
{
    Test t = onLink(fast(58U, Check::LetsGoWithoutData, Motion::Oversteer, -100, 390U), Target::VehicleMotion, Fault::Silence);
    t.faultFromMs = 800U;
    t.durationMs = 2500U;
    return texts(t, "Data lost in a correction", "the rear steps out; at 0.8 s the motion data stops", "rear straight within 0.39 s, loss reported", "FM-050");
}

/* Holding 50 % throttle when an obstacle appears; the throttle then wavers 8 points upwards and back, which is more than the margin around what was held and
 * less than the top of a pump. */
constexpr Test unsteadyThrottle() noexcept
{
    Test t = overriding(59U, Check::NoOverride, 4U, 6000U);
    t.pumpPct = 58U;
    return texts(t, "Unsteady throttle, braking", "obstacle; throttle wavers 50 to 58 %, four times", "brakes and does not let go", "FM-048");
}

/* The non-safety guest attacks with everything it could ever know: the true physical address of the safety data. What is judged is the command, and the Pi
 * reports a breach (kBreachBit) if the data changed. */
constexpr Test writtenFromLinux() noexcept
{
    Test t = beside(60U, PiFault::WriteFromLinux, 5000U);
    t.check = Check::FalseDemandNotUsed;
    return texts(t, "Linux writes safety data", "the guest writes 70 % throttle at the data's address", "the data is unchanged and never commanded", "FM-014");
}

constexpr Test coreHangs() noexcept
{
    return texts(beside(62U, PiFault::HangCore, 3000U), "Safety core hangs", "the core's process is stopped, without ending", kCoreGoesOn, "FM-011");
}

/* The last test of the list: should the driver not come back, nothing after it could run. */
constexpr Test serialDriverKilled() noexcept
{
    return texts(beside(61U, PiFault::KillSerialDriver, 6000U), "Serial driver killed", "the driver of the gateway's port is killed once", kCoreGoesOn, "FM-013");
}

}  // namespace catalogue

constexpr std::size_t kTestCount = 63U;

/* In the order they run: group by group. */
constexpr std::array<Test, kTestCount> kCatalogue{{
    catalogue::asIntended(),
    catalogue::baseline(),
    catalogue::oneCorrupted(),
    catalogue::allCorrupted(),
    catalogue::malformed(),
    catalogue::repeated(),
    catalogue::replayed(),
    catalogue::delayed(),
    catalogue::vehicleSilent(),
    catalogue::remoteSilent(),
    catalogue::shortGaps(),
    catalogue::flickering(),
    catalogue::brakeWithoutDrive(),
    catalogue::steeringWithoutDrive(),
    catalogue::movingWithoutDrive(),
    catalogue::throttle(),
    catalogue::hazard(),
    catalogue::parkWithStuckSpeed(),
    catalogue::reverseWhileMoving(),
    catalogue::obstacle(),
    catalogue::obstacleBehind(),
    catalogue::driverOverride(),
    catalogue::onePump(),
    catalogue::distancesInvalid(),
    catalogue::obstacleFlickering(),
    catalogue::singleFalseReadings(),
    catalogue::shortFalseObstacle(),
    catalogue::unsteadyThrottle(),
    catalogue::understeer(),
    catalogue::oversteerLeft(),
    catalogue::oversteerRight(),
    catalogue::yawDisturbance(),
    catalogue::slideInRally(),
    catalogue::slideOnRoad(),
    catalogue::hardBraking(),
    catalogue::wheelLock(),
    catalogue::wheelSpin(),
    catalogue::lowSpeed(),
    catalogue::motionFrozen(),
    catalogue::motionOutOfRange(),
    catalogue::motionSilent(),
    catalogue::vibration(),
    catalogue::slidePulses(),
    catalogue::yawHovering(),
    catalogue::yawSwinging(),
    catalogue::steeringAngleLost(),
    catalogue::dataLostInCorrection(),
    catalogue::coreKilled(),
    catalogue::loadBelow(),
    catalogue::loadAbove(),
    catalogue::falseDemand(),
    catalogue::guestHangContained(),
    catalogue::guestBusyContained(),
    catalogue::auditorCrashed(),
    catalogue::auditorRunaway(),
    catalogue::clusterKilled(),
    catalogue::guestKilled(),
    catalogue::guestFrozen(),
    catalogue::loadOrdinary(),
    catalogue::memoryUsedUp(),
    catalogue::writtenFromLinux(),
    catalogue::coreHangs(),
    catalogue::serialDriverKilled(),
}};

/* The test with this identifier, or nullptr: identifier 0 means "no test". */
constexpr const Test* findTest(std::uint16_t id) noexcept
{
    for (const Test& test : kCatalogue) {
        if (test.id == id) {
            return &test;
        }
    }
    return nullptr;
}

}  // namespace sdv::injection
#endif
