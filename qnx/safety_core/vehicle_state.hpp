/* The vehicle state the safety core publishes (qnx/safety_core/README.md; C++17, no operating system calls, so the laptop test uses the same code).
 *
 * One region, one writer (the safety core), any number of readers (the cluster, the auditor, the infotainment through its read-only mapping).
 * A reader never writes into it. The core does not decide from it either: it keeps its own copy of the same layout in memory no other program can reach
 * (safety_core.hpp), so that a program that does write into the shared one deceives its readers but not the core. The region holds a slot for the last accepted state of each kind of frame and the core's counters.
 *
 * A slot is a sequence lock: the writer makes `sequence` odd, writes, makes it even; a reader copies the value and keeps the copy only if the
 * number was even and the same before and after. The copy reads bytes that the writer may be writing, which the C++ memory model calls a data
 * race; the retry makes the result correct in practice (the same method as the S14 latency test) and it is a known deviation, to be replaced by
 * word-wise atomic accesses if the safety argument needs the formal guarantee.
 *
 * Names: units are in the names (docs/architecture/naming_convention.md). `publishedAtMs` is the host's monotonic clock; it is what a reader uses to
 * tell a state that stopped being updated from a current one (the sender's `timestampMs` is the sender's own clock and says nothing about that). */
#ifndef SDV_CORE_VEHICLE_STATE_HPP
#define SDV_CORE_VEHICLE_STATE_HPP

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace sdv::core {

constexpr uint32_t kRegionMagic = 0x43564453U;   // "SDVC" in little-endian bytes
constexpr uint32_t kRegionVersion = 14U;
constexpr const char* kRegionName = "/sdv_vehicle_state";   // under /dev/shmem on QNX

/* Why the core refused something. The first group is the link layer's DecodeStatus (frame.hpp), the second the core's own checks. */
enum class Reject : uint8_t {
    DecodeTooShort, DecodeTooLong, DecodeBadEncoding, DecodeBadLength, DecodeBadCrc, DecodeBadVersion, DecodeBadChannel,
    UnknownUnit, TestChannel, UnknownType, BadLength, Repeated, Old, TimestampBackwards, Late,
    Count
};
constexpr size_t kRejectCount = static_cast<size_t>(Reject::Count);
const char* rejectName(Reject reason);

/* Type 1 of the link frame (docs/architecture/link_frame.md): made-up vehicle values for the link test; the real signal table replaces it. */
struct VehicleState {
    uint32_t counter = 0U;        // the sender's frame counter of the frame this state came from
    uint32_t timestampMs = 0U;    // the sender's own clock
    std::array<uint16_t, 4> cornerMm{};
    uint16_t speedMmPerS = 0U;
    uint8_t flags = 0U;           // bit 0: valid
    uint8_t unused = 0U;
};

/* Type 2 of the link frame (simulation signals, see esp32/common/sim_signals.hpp): the vehicle's drive state. */
struct DriveState {
    uint32_t counter = 0U;
    uint32_t timestampMs = 0U;
    uint8_t gear = 'P';          // 'P' 'R' 'N' 'D'
    uint8_t batteryPct = 0U;
    uint8_t motorTempC = 0U;
    uint8_t lights = 0U;         // bits: left blinker, right blinker, low beam, high beam, brake lamp, hazard
    uint8_t warnings = 0U;       // bits: ABS, obstacle, fault, battery
    uint8_t unused = 0U;
    uint16_t motorRpm = 0U;
    uint16_t unused2 = 0U;
};

/* Type 5 of the link frame: the vehicle's motion sensor, full-size, with gravity already removed from the accelerations by the vehicle, and the front steering angle
 * it has applied (it converts the steering wheel's demand with its own calibration). The rear angle is not reported: the core sets it. */
struct MotionState {
    uint32_t counter = 0U;
    uint32_t timestampMs = 0U;
    std::array<int16_t, 3> accelCmPerS2{};   // x forward, y left, z up
    std::array<int16_t, 3> rateDeciDegPerS{};   // about x, y, z
    int16_t rollDeciDeg = 0;                  // the vehicle's own estimate of its attitude, for the display
    int16_t pitchDeciDeg = 0;
    int16_t frontSteerDeciDeg = 0;            // equivalent single-wheel angle, positive left
    int16_t unused2 = 0;
    uint8_t validity = 0U;                    // bits kMotionAccelValid, kMotionRatesValid, kMotionSteeringValid
    uint8_t unused[3] = {0U, 0U, 0U};
};
constexpr uint8_t kMotionAccelValid = 0x01U;
constexpr uint8_t kMotionRatesValid = 0x02U;
constexpr uint8_t kMotionSteeringValid = 0x04U;

/* Type 3 of the link frame (simulation signals): what the driver asks for at the remote. Published as received. */
struct RemoteDemands {
    uint32_t counter = 0U;
    uint32_t timestampMs = 0U;
    uint8_t throttlePct = 0U;
    uint8_t brakePct = 0U;
    int8_t steeringPct = 0;      // -100 left to +100 right
    uint8_t gearRequest = 'P';
    uint8_t buttons = 0U;        // bit 0 hazard lights, bit 1 horn, bit 2 rally mode, bits 3 to 6 joystick up, down, forward, back
    int8_t trimPct = 0;          // the steering trim, -100 to +100 of its travel (right is positive); the core limits what it does (control_logic.hpp)
    uint8_t unused[2] = {0U, 0U};
};

/* Type 16 of the link frame: the gateway's own status. */
struct GatewayStatus {
    uint32_t counter = 0U;
    uint32_t timestampMs = 0U;
    uint32_t queued = 0U;
    uint32_t droppedQueueFull = 0U;
    uint32_t droppedUsbFull = 0U;
    uint32_t framesFromPi = 0U;        // frames the gateway received from the core on the USB port
    uint32_t framesToRadio = 0U;       // of those, sent over the radio (the gateway sends the latest every 30 ms; one replaced before its send is not counted)
    uint32_t droppedFromPi = 0U;       // of those, not sent (radio refused, or the frame could not be unwrapped)
    uint32_t msSinceFromPi = 0xFFFFFFFFU;   // the gateway's own clock; 0xFFFFFFFF: it has received nothing from the core yet
    uint32_t failsafeSent = 0U;        // drive commands the gateway made itself from the remote's demands while the core was out (esp32/common/failsafe_relay.hpp)
    uint32_t failsafeRefused = 0U;     // of those, refused by the radio
    uint32_t piMissing = 0U;           // frames missing in the core's counter as the gateway received them: lost in the Pi or on the cable
    uint32_t piLongestGapMs = 0U;      // the longest wait between two frames from the core, in the gateway's last second
    uint32_t piLongGaps = 0U;          // waits of 100 ms or more between two frames from the core, since the gateway started
};

/* The last frame the core accepted, whatever its kind: what the auditor needs to join the core's record to a fault injection record (the injection's test tag,
 * the sender's counter and timestamp; link_frame.md). The core only passes the tag on; it does not act on it. */
struct LastFrame {
    uint32_t counter = 0U;
    uint32_t timestampMs = 0U;
    uint16_t testTag = 0U;
    uint8_t unit = 0U;
    uint8_t type = 0U;
};

/* What the safety functions did in the core's last command, for whatever has to tell the driver (the cluster). Each 0 or 1. */
struct AssistReport {
    uint8_t emergencyBraking = 0U;        // braking for an obstacle
    uint8_t emergencyUnavailable = 0U;    // emergency braking cannot see the path
    uint8_t stabilityActing = 0U;         // correcting oversteer or understeer
    uint8_t stabilityUnavailable = 0U;    // the stability control cannot act
    uint8_t emergencyWarning = 0U;        // about to brake for an obstacle; not part of the command, only of this report
    uint8_t emergencyThrottleCut = 0U;    // emergency braking takes the throttle away (within its gap, or braking); only of this report
    std::array<uint8_t, 2> unused{};
};

/* The lights the core's last command asks the vehicle for, in the drive state's `lights` bits (DriveState above). The vehicle does not report the lights it
 * switched (its frame's are 0), so this is what the cluster shows: what was commanded, not what was confirmed. */
struct LightsReport {
    uint8_t lights = 0U;
    std::array<uint8_t, 3> unused{};
};

/* Why cruise control last ended, or was not engaged or changed as proposed. */
enum class CruiseEnd : uint8_t { None, Request, Brake, Gear, Braking, Stability, DataLost, Blind, TooSlow, TooFast, NotHeld, Proposal };
constexpr uint8_t kCruiseFollowing = 0x01U;   // slower than set behind a slower vehicle
constexpr uint8_t kCruiseClimbing = 0x02U;    // uphill: allowed to be slower than set
constexpr uint8_t kCruiseCharging = 0x04U;    // downhill

/* Cruise control as the core has it (cruise.hpp), for whatever shows it. */
struct CruiseReport {
    uint8_t active = 0U;
    uint8_t setKmh = 0U;           // 0 when not engaged
    uint8_t targetKmh = 0U;        // what is held now
    uint8_t flags = 0U;            // the kCruise bits above
    CruiseEnd why = CruiseEnd::None;
    uint8_t events = 0U;           // counts every end and refusal, so that a reader tells a new one
    std::array<uint8_t, 2> unused{};
};

/* The rear steering the infotainment asks for (rear_steer.hpp): the requests that reached the core and the round trip through Linux, measured from the arrival
 * of the vehicle's motion sample an angle was computed from to the core's taking the angle. The mean age is ageSumMs / (requests - unmatched). */
struct RearSteerReport {
    uint32_t requests = 0U;          // new requests taken
    uint32_t gaps = 0U;              // requests missing in the host's numbers
    uint32_t unmatched = 0U;         // computed from a motion sample the core does not remember: no age
    uint32_t late = 0U;              // older than kRearRequestMaxAgeMs
    uint32_t ageLastMs = 0U;
    uint32_t ageMaxMs = 0U;
    uint64_t ageSumMs = 0U;
    int16_t requestedDeciDeg = 0;    // the last angle asked for, 0.1 degree, positive left
    int16_t appliedDeciDeg = 0;      // the angle the core gives the command from it; the stability control overrides it while it corrects
    uint8_t applying = 0U;           // 1 while the core applies the infotainment's angle (0: none recent, or a safe state: returning to the centre)
    std::array<uint8_t, 3> unused{};
};

/* The vehicle's speed averaged over two turns of the speed sensor's shaft (speed_filter.hpp), as cruise control uses it (emergency braking takes the reading itself, 2026-12-13); the cluster's
 * speedometer shows it. */
struct SpeedReport {
    uint32_t speedMmPerS = 0U;       // full-size, as the vehicle's own reading
    uint16_t windowMs = 0U;          // how far back it averaged: two turns, or speed.average_max_s at low speed; 0: no current reading
    uint16_t unused = 0U;
};

/* The fault injection's test code as a sender's last accepted frame carried it (its test tag; docs/architecture/fault_injection.md): the number of the test
 * running at that sender, 0 outside a test. A development build of the core copies it here (a production build leaves the slots unwritten), so that whatever has
 * a fault to carry out can read it without a copy of its own, with activeTestCode(); the core itself never reads it. */
struct TestCode {
    uint16_t code = 0U;
    uint16_t unused = 0U;
};
constexpr size_t kTestCodeSenders = 2U;   // the vehicle (unit 1) and the remote (unit 2), in that order; the gateway's status frames carry no code

template <typename T>
struct Slot {
    std::atomic<uint32_t> sequence{0U};   // 0: never written; odd: being written
    uint32_t unused = 0U;
    uint64_t publishedAtMs = 0U;          // host monotonic clock of the last write
    T value{};
};

/* Written by the core only; a reader may load them at any time. Plain 64-bit counters (single writer, so a read-modify-write is not needed). */
struct Counters {
    std::atomic<uint64_t> accepted{0U};
    std::atomic<uint64_t> framesMissing{0U};   // sum of the gaps seen in accepted sequences
    std::atomic<uint64_t> senderRestarts{0U};
    std::atomic<uint64_t> bytesRead{0U};
    std::atomic<uint64_t> commandsSent{0U};            // drive commands written to the gateway
    std::atomic<uint64_t> commandWriteFailures{0U};    // writes that did not go through (the port would block, or failed)
    std::atomic<uint32_t> commandMode{0U};             // what the last command was: see CommandMode in control_logic.hpp
    std::atomic<uint32_t> pid{0U};                     // the core's process, for the core watch (qnx/core_watch), which ends it if it stops commanding
    std::array<std::atomic<uint64_t>, kRejectCount> rejected{};
};

struct Region {
    uint32_t magic = 0U;     // written last by the core, so a reader that sees it sees an initialised region
    uint32_t version = 0U;
    uint32_t sizeBytes = 0U;
    uint32_t unused = 0U;
    Slot<VehicleState> vehicle{};
    Slot<DriveState> drive{};
    Slot<RemoteDemands> remote{};
    Slot<MotionState> motion{};
    Slot<GatewayStatus> gateway{};
    Slot<AssistReport> assist{};
    Slot<CruiseReport> cruise{};
    Slot<LightsReport> lights{};
    Slot<RearSteerReport> rear{};
    Slot<SpeedReport> speed{};
    Slot<LastFrame> lastFrame{};
    std::array<Slot<TestCode>, kTestCodeSenders> testCode{};
    Counters counters{};
};

/* The writer's side. */
template <typename T>
void publish(Slot<T>& slot, const T& value, uint64_t nowMs) noexcept
{
    const uint32_t before = slot.sequence.load(std::memory_order_relaxed);
    slot.sequence.store(before + 1U, std::memory_order_relaxed);
    std::atomic_thread_fence(std::memory_order_release);
    slot.value = value;
    slot.publishedAtMs = nowMs;
    slot.sequence.store(before + 2U, std::memory_order_release);
}

/* The reader's side: true and the copy if a consistent value was read within `tries` attempts; false if the slot was never written or kept changing. */
template <typename T>
bool readConsistent(const Slot<T>& slot, T& value, uint64_t& publishedAtMs, int tries = 8) noexcept
{
    for (int attempt = 0; attempt < tries; ++attempt) {
        const uint32_t first = slot.sequence.load(std::memory_order_acquire);
        if ((first == 0U) || ((first & 1U) != 0U)) {
            continue;
        }
        std::memcpy(&value, &slot.value, sizeof(T));
        publishedAtMs = slot.publishedAtMs;
        std::atomic_thread_fence(std::memory_order_acquire);
        if (slot.sequence.load(std::memory_order_relaxed) == first) {
            return true;
        }
    }
    return false;
}

/* The test code in force at `nowMs` (the host's monotonic clock): that of the vehicle or the remote, from a frame accepted at most `maxAgeMs` ago, 0 if none.
 * A reader that carries out a fault does so when this changes to the number it is waiting for, not on every read. */
uint16_t activeTestCode(const Region& region, uint64_t nowMs, uint64_t maxAgeMs) noexcept;

/* Prepares a zeroed region for use (the core calls this once when it creates it). */
void initialise(Region& region) noexcept;

/* True if a mapped region looks like one the core wrote: the magic, the version and the size. */
bool looksValid(const Region& region) noexcept;

}  // namespace sdv::core
#endif
