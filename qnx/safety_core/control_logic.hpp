/* What the safety core answers: the drive command (qnx/safety_core/README.md; C++17, no operating system calls).
 * Version 1 of the answer is deliberately simple and is NOT a validated safety function. It is the smallest rule set that closes the loop (remote demands in,
 * a command out through the gateway), so that the whole path can be built, shown and tested; the real functions (emergency braking, arbitration, steering,
 * gear and the rest of the item) replace it, each against its safety goal.
 *
 * The safety functions (emergency braking, stability control) work on top of this answer: assist.hpp.
 *
 * Inputs: the last accepted state in the region and how old it is (the host's clock, `publishedAtMs`). Output: a command, and why.
 *   remote demands and vehicle state both current  -> the demands, limited: throttle at most kMaxThrottlePct, never throttle while braking, steering within
 *                                                      -100..100, and always a gear: the lever's, taken over only at a standstill (the vehicle's own speed
 *                                                      is at most kStandstillMmPerS and its motor does not turn faster than kStandstillRpm,
 *                                                      so that a speed stuck at zero is not enough) and held while the vehicle moves (GearGuard)
 *   the remote stale or never seen                 -> safe state: no throttle, kSafeStateBrakePct brake, steering centred, hazard lights, the gear unchanged
 *   the vehicle's state stale or never seen        -> safe state (the core cannot judge what it cannot see): no throttle, hazard lights, the gear unchanged;
 *                                                      while the remote's demands are current, the driver's steering and the larger of their brake and
 *                                                      kSafeStateBrakePct; otherwise as for a stale remote
 * The vehicle's state is two states here, the speed and the drive state (which carries the gear). In a safe state the current gear is repeated; when the gear is
 * not current, Park is commanded only if a current speed shows a standstill, and otherwise the gear byte is kGearKeep (no gear commanded).
 * A source that was lost is not taken back with its first frame: it has to be current without a break (never older than kReturnGapMs) for kReturnAfterMs, or a
 * link that comes and goes would switch the command back and forth (SourceReturn). Until then it counts as lost, with one exception: the brake of a remote that
 * is heard again is taken at once if it is larger than the safe state's, because braking harder cannot swing anything.
 * "Stale" is a state older than kStaleAfterMs on the host's clock. When to send is CommandTiming's: at once on new motion data, otherwise on a timer, so the
 * command is also the gateway's heartbeat. */
#ifndef SDV_CORE_CONTROL_LOGIC_HPP
#define SDV_CORE_CONTROL_LOGIC_HPP

#include <array>
#include <cstddef>
#include <cstdint>

#include "frame.hpp"
#include "frame_checker.hpp"
#include "vehicle_state.hpp"

namespace sdv::core {

constexpr uint64_t kCommandPeriodMs = 30U;      // without motion data
constexpr uint64_t kCommandMinGapMs = 10U;      // commands are never closer, however fast motion data comes
constexpr uint64_t kMotionLateMs = 15U;         // while motion data flows, the timer waits this much longer than a period for the next reading
constexpr uint64_t kStaleAfterMs = 470U;         // 500 until 2026-12-12: the gateway keeps the core's latest command up to about 30 ms (since the trio redo), and the safe state must reach the vehicle within 0.55 s of its last frame (injection test 4)
constexpr uint64_t kReturnAfterMs = 1000U;      // a lost source has to be good for this long before the safe state is left
constexpr uint64_t kReturnGapMs = 200U;         // and "good" is never older than this: a few periods of the senders, which send every 30 to 60 ms
constexpr uint8_t kMaxThrottlePct = 80U;
constexpr int kTrimAuthorityPct = 20;   // the steering trim moves the centre by at most this share of the steering range (decisions.md, A-022; 10 until 2026-12-11, the author: more amplitude, as the gateway's failsafe)
constexpr uint8_t kSafeStateBrakePct = 30U;
constexpr uint16_t kStandstillMmPerS = 50U;
constexpr uint16_t kStandstillRpm = 20U;   // about what the motor turns at kStandstillMmPerS in the simulated vehicle
constexpr uint8_t kGearKeep = 0U;   // the command's gear byte when the core commands no gear: the vehicle leaves the engaged one

enum class CommandMode : uint32_t { Normal = 0U, RemoteStale = 1U, VehicleStale = 2U };

struct DriveCommand {
    uint8_t throttlePct = 0U;
    uint8_t brakePct = 0U;
    int8_t steeringPct = 0;
    uint8_t gear = 'P';   // 'P' 'R' 'N' 'D', or kGearKeep
    uint8_t flags = 0U;   // the kFlag bits below
    int16_t rearAngleDeciDeg = 0;   // the rear wheels' angle in 0.1 degree, positive left; the vehicle turns it into a servo position. Only the safety core
                                    // moves it (assist.hpp)
    uint8_t assistState = 0U;     // the stability control's StabilityState
    uint8_t body = 0U;            // lights and horn: the kBody bits below (body_controls.hpp)
};
constexpr uint8_t kFlagHazard = 0x01U;
constexpr uint8_t kFlagSafeState = 0x02U;               // the core has taken the throttle away
constexpr uint8_t kFlagEmergencyBraking = 0x04U;        // the core is braking for an obstacle
constexpr uint8_t kFlagEmergencyUnavailable = 0x08U;    // it cannot see the path: the driver is to be told
constexpr uint8_t kFlagStabilityUnavailable = 0x10U;    // the stability control cannot act: the driver is to be told

constexpr uint8_t kBodyLeftIndicator = 0x01U;
constexpr uint8_t kBodyRightIndicator = 0x02U;
constexpr uint8_t kBodyLowBeam = 0x04U;
constexpr uint8_t kBodyHighBeam = 0x08U;
constexpr uint8_t kBodyHorn = 0x10U;

/* Bits of the remote demands' buttons byte (link_frame.md, type 3). */
constexpr uint8_t kButtonHorn = 0x02U;
constexpr uint8_t kButtonJoyUp = 0x08U;
constexpr uint8_t kButtonJoyDown = 0x10U;
constexpr uint8_t kButtonJoyForward = 0x20U;
constexpr uint8_t kButtonJoyBack = 0x40U;

struct Decision {
    DriveCommand command;
    CommandMode mode = CommandMode::RemoteStale;
};

/* When the next command is due. A new reading of the vehicle's motion is answered at once, so that a correction does not wait for a timer; without one the
 * command goes out on the timer. While readings flow, the timer allows the next one to be a little late, or it would fire just before each. */
class CommandTiming {
public:
    explicit CommandTiming(uint64_t startMs) noexcept : lastMs_(startMs) {}

    /* True if a command is to be sent at `nowMs`; it is then taken as sent. `motionSequence` is the sequence of the region's motion slot. */
    bool due(uint64_t nowMs, uint32_t motionSequence) noexcept;

    /* How long from `nowMs` until the timer would send, so that a caller waiting for data can wake in time. */
    uint64_t waitMs(uint64_t nowMs) const noexcept;

private:
    uint64_t timerMs() const noexcept;

    uint64_t lastMs_;
    uint32_t answered_ = 0U;
    uint64_t motionAtMs_ = 0U;   // when a new reading was last answered
    bool flowing_ = false;
};

/* The gear commanded while all is well. The remote's lever is always in some gear; it is taken over only at a standstill, and while the vehicle moves the core
 * holds the gear it took over. It does not command what the vehicle last reported: a report can be older than the change it should show, and a Park from before
 * the vehicle pulled away would be commanded to a moving vehicle. Only a core that has taken over nothing yet (restarted while the vehicle moves) takes the
 * report, once. */
class GearGuard {
public:
    /* `lever` and `reported` as received, possibly no gear at all. Returns kGearKeep only if neither has ever given one. */
    uint8_t select(uint8_t lever, uint8_t reported, bool standstill) noexcept;

private:
    uint8_t accepted_ = kGearKeep;
};

/* Whether a source is trusted. One that has never been seen to be lost is trusted as long as it is current; after a loss, only once it has been good again
 * without a break for kReturnAfterMs. */
class SourceReturn {
public:
    /* Call with every decision: `current` is whether the source is not stale, `ageMs` how old it is (looked at only if current). */
    bool trusted(bool current, uint64_t ageMs, uint64_t nowMs) noexcept;

private:
    bool lost_ = false;
    bool counting_ = false;
    uint64_t goodSinceMs_ = 0U;
};

/* All that a decision remembers from the decisions before it. The vehicle's two states are one source here. */
struct DecisionMemory {
    GearGuard gear{};
    SourceReturn remote{};
    SourceReturn vehicle{};
};

/* The command for the region contents at `nowMs` (the host's monotonic clock). No I/O. */
Decision decide(const Region& region, uint64_t nowMs, DecisionMemory& memory);

/* The wire bytes of a drive command frame (COBS and the delimiter) with the core's counter and the time `timestampMs` since it started. Returns the size,
 * or 0 if it does not fit. `testTag` is the frame's test tag (A-039): zero, except in a development build while the fault agent reports a fault (fault_echo.hpp);
 * it changes nothing of the command. */
size_t encodeCommand(const DriveCommand& command, uint32_t counter, uint32_t timestampMs, uint8_t* out, size_t capacity, uint16_t testTag = 0U);

}  // namespace sdv::core
#endif
