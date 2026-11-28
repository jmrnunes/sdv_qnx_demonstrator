/* What the safety core answers: the drive command (qnx/safety_core/README.md; C++17, no operating system calls).
 * Version 1 of the answer is deliberately simple and is NOT a validated safety function. It is the smallest rule set that closes the loop (remote demands in,
 * a command out through the gateway), so that the whole path can be built, shown and tested; the real functions (emergency braking, arbitration, steering,
 * gear and the rest of the item) replace it, each against its safety goal.
 *
 * Inputs: the last accepted state in the region and how old it is (the host's clock, `publishedAtMs`). Output: a command, and why.
 *   remote demands and vehicle state both current  -> the demands, limited: throttle at most kMaxThrottlePct, never throttle while braking, steering within
 *                                                      -100..100, a gear change passed on only at a standstill (the vehicle's own speed is at most
 *                                                      kStandstillMmPerS)
 *   the remote stale or never seen                 -> safe state: no throttle, kSafeStateBrakePct brake, steering centred, hazard lights, the gear unchanged
 *   the vehicle's state stale or never seen        -> safe state (the core cannot judge what it cannot see): no throttle, hazard lights, the gear unchanged;
 *                                                      while the remote's demands are current, the driver's steering and the larger of their brake and
 *                                                      kSafeStateBrakePct; otherwise as for a stale remote
 * The vehicle's state is two states here, the speed and the drive state (which carries the gear). In a safe state the current gear is repeated; when the gear is
 * not current, Park is commanded only if a current speed shows a standstill, and otherwise the gear byte is kGearKeep (no gear commanded).
 * "Stale" is a state older than kStaleAfterMs on the host's clock. The command is sent every kCommandPeriodMs and so is also the gateway's heartbeat. */
#ifndef SDV_CORE_CONTROL_LOGIC_HPP
#define SDV_CORE_CONTROL_LOGIC_HPP

#include <array>
#include <cstddef>
#include <cstdint>

#include "frame.hpp"
#include "frame_checker.hpp"
#include "vehicle_state.hpp"

namespace sdv::core {

constexpr uint64_t kCommandPeriodMs = 50U;
constexpr uint64_t kStaleAfterMs = 500U;
constexpr uint8_t kMaxThrottlePct = 80U;
constexpr uint8_t kSafeStateBrakePct = 30U;
constexpr uint16_t kStandstillMmPerS = 50U;
constexpr uint8_t kGearKeep = 0U;   // the command's gear byte when the core commands no gear: the vehicle leaves the engaged one

enum class CommandMode : uint32_t { Normal = 0U, RemoteStale = 1U, VehicleStale = 2U };

struct DriveCommand {
    uint8_t throttlePct = 0U;
    uint8_t brakePct = 0U;
    int8_t steeringPct = 0;
    uint8_t gear = 'P';   // 'P' 'R' 'N' 'D', or kGearKeep
    uint8_t flags = 0U;   // bit 0 hazard lights, bit 1 safe state (the core has taken the throttle away)
};
constexpr uint8_t kFlagHazard = 0x01U;
constexpr uint8_t kFlagSafeState = 0x02U;

struct Decision {
    DriveCommand command;
    CommandMode mode = CommandMode::RemoteStale;
};

/* The command for the region contents at `nowMs` (the host's monotonic clock). Pure: no I/O. */
Decision decide(const Region& region, uint64_t nowMs);

/* The wire bytes of a drive command frame (COBS and the delimiter) with the core's counter and the time `timestampMs` since it started. Returns the size,
 * or 0 if it does not fit. `testTag` is the frame's test tag (A-039): zero, except in a development build while the fault agent reports a fault (fault_echo.hpp);
 * it changes nothing of the command. */
size_t encodeCommand(const DriveCommand& command, uint32_t counter, uint32_t timestampMs, uint8_t* out, size_t capacity, uint16_t testTag = 0U);

}  // namespace sdv::core
#endif
