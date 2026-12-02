#include "frame_checker.hpp"

namespace sdv::core {

namespace {

CheckResult refused(Reject reason)
{
    CheckResult result;
    result.verdict = Verdict::Refused;
    result.reason = reason;
    return result;
}

CheckResult accepted(Verdict verdict, uint32_t framesMissing = 0U)
{
    CheckResult result;
    result.verdict = verdict;
    result.framesMissing = framesMissing;
    return result;
}

/* The length the payload of a known (unit, type) must have; 0 and false if the unit does not send that type. */
bool expectedLength(uint8_t unit, uint8_t type, size_t& length)
{
    if ((unit == kUnitVehicle) && (type == kTypeVehicleState)) {
        length = kVehicleStateLength;
        return true;
    }
    if ((unit == kUnitVehicle) && (type == kTypeVehicleDrive)) {
        length = kVehicleDriveLength;
        return true;
    }
    if ((unit == kUnitVehicle) && (type == kTypeVehicleMotion)) {
        length = kVehicleMotionLength;
        return true;
    }
    if ((unit == kUnitRemote) && (type == kTypeRemoteDemands)) {
        length = kRemoteDemandsLength;
        return true;
    }
    if ((unit == kUnitGateway) && (type == kTypeGatewayStatus)) {
        length = kGatewayStatusLength;
        return true;
    }
    return false;
}

}  // namespace

CheckResult FrameChecker::check(const sdv::link::Frame& frame)
{
    if (frame.unit >= kTrackedUnits) {
        return refused(Reject::UnknownUnit);
    }
    if (frame.channel != sdv::link::Channel::Data) {
        return refused(Reject::TestChannel);
    }
    size_t length = 0U;
    if (!expectedLength(frame.unit, frame.type, length)) {
        return refused(Reject::UnknownType);
    }
    if (frame.length != length) {
        return refused(Reject::BadLength);
    }

    UnitTrack& track = tracks_[frame.unit];
    CheckResult result = accepted(Verdict::Accepted);
    if (track.seen) {
        const bool timestampBackwards = frame.timestampMs < track.lastTimestampMs;
        if (frame.counter == track.lastCounter) {
            return refused(Reject::Repeated);
        }
        if (frame.counter > track.lastCounter) {
            if (timestampBackwards) {
                return refused(Reject::TimestampBackwards);
            }
            if (frame.counter > (track.lastCounter + 1U)) {
                result = accepted(Verdict::AcceptedAfterGap, frame.counter - track.lastCounter - 1U);
            }
        } else if (timestampBackwards) {
            result = accepted(Verdict::AcceptedAfterRestart);
        } else {
            return refused(Reject::Old);
        }
    }
    track.seen = true;
    track.lastCounter = frame.counter;
    track.lastTimestampMs = frame.timestampMs;
    return result;
}

}  // namespace sdv::core
