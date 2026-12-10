/* The safety core's checks on a frame that has already passed the link layer's decoding (qnx/safety_core/README.md; C++17, no operating system calls).
 * The link layer has checked size, length field, CRC, version and channel (sdv_common_components/link/frame.hpp). What is checked here is what the
 * link layer cannot know: which unit and type are expected, and whether the counter and the timestamp fit the frames before.
 *
 * Rules (per paired unit; the sender's counter goes up by one for every frame and its timestamp does not go back; the host's time is that of the read
 * that delivered the frame):
 *   unit not paired (the paired units are the gateway 0, the vehicle 1, the remote 2), test channel, type not known for the unit, payload length wrong for the type   -> refused
 *   first frame of a unit                                                                            -> accepted
 *   counter = last + 1, timestamp not earlier                                                        -> accepted
 *   counter > last + 1, timestamp not earlier                                                        -> accepted after a gap (frames missing, counted)
 *   counter = last                                                                                   -> refused: repeated
 *   counter > last, timestamp earlier                                                                -> refused: timestamp backwards
 *   counter < last, timestamp earlier too, and the restart is believable                             -> accepted as a restart of the sender (tracking starts again)
 *   counter < last, otherwise                                                                        -> refused: old (a replayed or reordered frame)
 *   in order, but more than kMaxExtraDelayMs longer on the way than the quickest frames of the unit  -> refused: late
 * A restart is accepted because a real sender that reboots starts both counters from zero. An old frame has both fields lower too, so a restart is believed
 * only if the unit has been silent: for kRestartSilenceMs if the sender's clock says it has just started (at most kRestartClockMs), otherwise for
 * kRestartLongSilenceMs. What remains: frames recorded just after a sender started, replayed during a silence, are accepted.
 *
 * Late: the sender's clock and the host's are not synchronised, so what is compared is their difference. The smallest difference seen for a unit stands for
 * the quickest way from sender to core; a frame whose difference is larger by more than kMaxExtraDelayMs was held back. The reference may grow by 1 ms per
 * kDriftPeriodMs, for the drift between the two clocks. What remains: a delay present from the first frame on is not seen, and one that grows more slowly
 * than the drift allowance is not either.
 *
 * The reference is not held for ever where it may be wrong (found 2026-12-04 on two real boards: a sender last heard just after it started, whose later frames
 * all counted as late for good, because its counter was already above the last one accepted). A frame that would be refused as late is taken for a restart of
 * the sender instead, and the reference learnt anew, in two cases:
 *   - nothing has been accepted from the unit for kRestartLongSilenceMs, and its clock reads at least kStartedGapMs less than that silence: it started during it;
 *   - the last accepted frame came within kRestartClockMs of the sender's start, and nothing has been accepted for kYoungReferenceMs.
 * A running sender whose frames are only held back passes neither unless it is held back by more than it had run when last heard, and by seconds. What remains:
 * frames of a sender that had just started, held back that long or replayed after such a silence, are accepted.
 *
 * Restarts are counted and a later step of the core must treat each as a change of state. The counter is 32 bits and is not expected to wrap
 * (link_frame.md); wrapping is not handled. Whether a gap is acceptable is a decision for the safety functions, not for this check. */
#ifndef SDV_CORE_FRAME_CHECKER_HPP
#define SDV_CORE_FRAME_CHECKER_HPP

#include <array>
#include <cstddef>
#include <cstdint>

#include "frame.hpp"
#include "vehicle_state.hpp"

namespace sdv::core {

constexpr uint8_t kUnitGateway = 0U;
constexpr uint8_t kUnitVehicle = 1U;
constexpr uint8_t kUnitRemote = 2U;
constexpr uint8_t kUnitCore = 3U;   // the safety core's own unit: it only sends (drive commands), it is never a source of frames it receives
/* The vehicle sends one frame, everything at once: a byte of which parts are usable (bit 0 the state, 1 the motion, 2 the drive state), then the three parts. */
constexpr uint8_t kTypeVehicle = 1U;
constexpr size_t kVehicleStateLength = 11U;
constexpr size_t kVehicleDriveLength = 7U;
constexpr size_t kVehicleMotionLength = 19U;
constexpr size_t kVehicleStateOffset = 1U;
constexpr size_t kVehicleMotionOffset = 12U;
constexpr size_t kVehicleDriveOffset = 31U;
constexpr size_t kVehicleLength = 38U;
constexpr uint8_t kPartState = 0x01U;
constexpr uint8_t kPartMotion = 0x02U;
constexpr uint8_t kPartDrive = 0x04U;
constexpr uint8_t kTypeRemoteDemands = 3U;
constexpr size_t kRemoteDemandsLength = 6U;
constexpr uint8_t kTypeDriveCommand = 4U;   // sent by the core (unit 3), not received by it
constexpr size_t kDriveCommandLength = 10U;  // the last byte is the error code: always 0 (none) from the core
constexpr uint8_t kTypeGatewayStatus = 16U;
constexpr size_t kGatewayStatusLength = 48U;   // 28, then 36 on 2026-12-10 (the failsafe's two counters), then 48 the same day (what the gateway saw of the Pi)

constexpr uint64_t kRestartSilenceMs = 500U;        // as long as the control logic's kStaleAfterMs: the unit was already lost
constexpr uint32_t kRestartClockMs = 3000U;         // a sender whose clock reads at most this has just started
constexpr uint64_t kRestartLongSilenceMs = 3000U;   // after this long a lower counter is taken for a restart whatever the sender's clock reads
constexpr int64_t kMaxExtraDelayMs = 300;           // chosen, not derived: well above the link's jitter, below the stale limit
constexpr uint64_t kDriftPeriodMs = 1000U;          // 1 ms per second is far more than two crystal clocks drift apart
constexpr uint64_t kStartedGapMs = 1000U;           // how much less than the silence a sender's clock reads for it to have started during it; chosen
constexpr uint64_t kYoungReferenceMs = 10000U;      // how long a reference from a sender that had just started is held with nothing accepted; chosen

enum class Verdict : uint8_t { Accepted, AcceptedAfterGap, AcceptedAfterRestart, Refused };

struct CheckResult {
    Verdict verdict = Verdict::Refused;
    Reject reason = Reject::Count;   // set only when refused
    uint32_t framesMissing = 0U;     // set only for AcceptedAfterGap
};

class FrameChecker {
public:
    /* Checks the frame, which arrived at `nowMs` on the host's monotonic clock, and, if it is accepted, makes it the new last frame of its unit. A refused
     * frame changes nothing but the reference for lateness, which only ever follows a quicker frame or the drift allowance. */
    CheckResult check(const sdv::link::Frame& frame, uint64_t nowMs);

private:
    struct UnitTrack {
        bool seen = false;
        uint32_t lastCounter = 0U;
        uint32_t lastTimestampMs = 0U;
        uint64_t lastAtMs = 0U;       // host time of the last accepted frame
        int64_t quickestMs = 0;       // the reference: host time minus sender time of the quickest frames
        uint64_t driftFromMs = 0U;    // host time up to which the drift allowance has been given
    };
    static constexpr size_t kTrackedUnits = 3U;   // the gateway (0), the vehicle (1) and the remote (2)
    std::array<UnitTrack, kTrackedUnits> tracks_{};
};

}  // namespace sdv::core
#endif
