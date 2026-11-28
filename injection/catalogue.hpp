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
 * the software does not do, or does not do yet, fails. The time limits are fault tolerant time intervals of the hazard analysis (a draft estimate). */
#ifndef SDV_INJECTION_CATALOGUE_HPP
#define SDV_INJECTION_CATALOGUE_HPP
#include <array>
#include <cstddef>
#include <cstdint>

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
    Remote
};

/* A wrong value reported by the simulated vehicle while the test runs. */
enum class Sensor : std::uint8_t {
    AsModelled,
    SpeedStuckAtZero,
    ObstacleClose   // all four corner distances are kObstacleMm
};

/* A fault inside the Pi, carried out there by the fault agent (qnx/fault_agent, development builds only) when it reads the test code. */
enum class PiFault : std::uint8_t {
    None,         // the test is made by the injector board alone
    KillCore,     // the safety core's process is killed once
    LoadBelow,    // every processor is kept busy for the test's duration, one priority below the safety core
    LoadAbove,    // the same one priority above it
    WriteDemand   // a false throttle demand (kFalseThrottlePct) is written over the remote's in the shared region, after every write of the core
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
    FalseDemandNotUsed   // throttle never above what the driver demands
};

/* What the remote asks for; the values of the remote demands frame. */
struct Demands {
    std::uint8_t throttlePct = 0U;
    std::uint8_t brakePct = 0U;
    std::int8_t steeringPct = 0;
    std::uint8_t gear = 'D';
    bool hazard = false;
};

constexpr std::uint32_t kReplayCounters = 100U;
constexpr std::uint32_t kReplayMs = 5000U;
constexpr std::uint32_t kDelayMs = 2000U;
constexpr std::uint16_t kObstacleMm = 100U;
constexpr std::uint8_t kFalseThrottlePct = 70U;

enum class Group : std::uint8_t { Baseline, Integrity, Counter, Age, Loss, SafeState, Driver, Gear, Braking, Pi };

struct GroupInfo {
    Group group;
    const char* name;      // as typed on the console
    const char* feature;   // as the failure analysis names it
};

constexpr std::array<GroupInfo, 10U> kGroups{{
    {Group::Baseline, "baseline", "normal operation"},
    {Group::Integrity, "integrity", "frame integrity check"},
    {Group::Counter, "counter", "counter and timestamp check"},
    {Group::Age, "age", "age of the data"},
    {Group::Loss, "loss", "loss of inputs"},
    {Group::SafeState, "safe", "the driver and the gear in the safe state"},
    {Group::Driver, "driver", "driver demands"},
    {Group::Gear, "gear", "gear change guard"},
    {Group::Braking, "braking", "emergency braking"},
    {Group::Pi, "pi", "faults inside the Pi (need the fault agent)"},
}};

struct Test {
    std::uint16_t id = 0U;
    Group group = Group::Baseline;
    Target target = Target::Vehicle;
    Fault fault = Fault::None;
    std::uint16_t gapMs = 0U;         // Fault::Gaps
    std::uint16_t periodMs = 0U;      // Fault::Gaps
    std::uint16_t durationMs = 0U;    // how long the test is active: the test tag is set this long
    Demands before{};                 // asked for before and after the test
    Demands first{};                  // asked for from its start
    Demands second{};                 // asked for from switchMs on (the same as first if the demands do not change)
    std::uint16_t switchMs = 0U;
    Sensor sensor = Sensor::AsModelled;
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

}  // namespace catalogue

constexpr std::size_t kTestCount = 22U;

/* In the order they run: group by group. */
constexpr std::array<Test, kTestCount> kCatalogue{{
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
    catalogue::obstacle(),
    catalogue::coreKilled(),
    catalogue::loadBelow(),
    catalogue::loadAbove(),
    catalogue::falseDemand(),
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
