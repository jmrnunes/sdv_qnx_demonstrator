/* The safety core's checks on a frame that has already passed the link layer's decoding (qnx/safety_core/README.md; C++17, no operating system calls).
 * The link layer has checked size, length field, CRC, version and channel (sdv_common_components/link/frame.hpp). What is checked here is what the
 * link layer cannot know: which unit and type are expected, and whether the counter and the timestamp fit the frames before.
 *
 * Rules (per paired unit; the sender's counter goes up by one for every frame and its timestamp does not go back):
 *   unit not paired (the paired units are the gateway 0, the vehicle 1, the remote 2), test channel, type not known for the unit, payload length wrong for the type   -> refused
 *   first frame of a unit                                                                            -> accepted
 *   counter = last + 1, timestamp not earlier                                                        -> accepted
 *   counter > last + 1, timestamp not earlier                                                        -> accepted after a gap (frames missing, counted)
 *   counter = last                                                                                   -> refused: repeated
 *   counter > last, timestamp earlier                                                                -> refused: timestamp backwards
 *   counter < last, timestamp earlier too                                                            -> accepted as a restart of the sender (tracking starts again)
 *   counter < last, timestamp not earlier                                                            -> refused: old (a replayed or reordered frame)
 * A restart is accepted because a real sender that reboots starts both counters from zero; the cost is that an old frame with both fields lower
 * looks like one. Restarts are counted and a later step of the core must treat each as a change of state. The counter is 32 bits and is not
 * expected to wrap (link_frame.md); wrapping is not handled. Whether a gap is acceptable is a decision for the safety functions, not for this check. */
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
constexpr uint8_t kTypeVehicleState = 1U;
constexpr size_t kVehicleStateLength = 11U;
constexpr uint8_t kTypeVehicleDrive = 2U;
constexpr size_t kVehicleDriveLength = 7U;
constexpr uint8_t kTypeRemoteDemands = 3U;
constexpr size_t kRemoteDemandsLength = 5U;
constexpr uint8_t kTypeDriveCommand = 4U;   // sent by the core (unit 3), not received by it
constexpr size_t kDriveCommandLength = 8U;
constexpr uint8_t kTypeVehicleMotion = 5U;
constexpr size_t kVehicleMotionLength = 19U;
constexpr uint8_t kTypeGatewayStatus = 16U;
constexpr size_t kGatewayStatusLength = 28U;

enum class Verdict : uint8_t { Accepted, AcceptedAfterGap, AcceptedAfterRestart, Refused };

struct CheckResult {
    Verdict verdict = Verdict::Refused;
    Reject reason = Reject::Count;   // set only when refused
    uint32_t framesMissing = 0U;     // set only for AcceptedAfterGap
};

class FrameChecker {
public:
    /* Checks the frame and, if it is accepted, makes it the new last frame of its unit. A refused frame changes nothing. */
    CheckResult check(const sdv::link::Frame& frame);

private:
    struct UnitTrack {
        bool seen = false;
        uint32_t lastCounter = 0U;
        uint32_t lastTimestampMs = 0U;
    };
    static constexpr size_t kTrackedUnits = 3U;   // the gateway (0), the vehicle (1) and the remote (2)
    std::array<UnitTrack, kTrackedUnits> tracks_{};
};

}  // namespace sdv::core
#endif
