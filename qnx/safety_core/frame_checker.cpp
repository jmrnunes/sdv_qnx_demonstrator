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

bool believableRestart(uint32_t senderClockMs, uint64_t silentMs) noexcept
{
    return (silentMs >= kRestartLongSilenceMs) || ((silentMs >= kRestartSilenceMs) && (senderClockMs <= kRestartClockMs));
}

/* Whether a frame that looks held back is rather the first sign of a sender whose clock reference no longer holds (frame_checker.hpp, "The reference is not held
 * for ever"). `lastClockMs` is the sender's clock in the last accepted frame. */
bool referenceExpired(uint32_t senderClockMs, uint32_t lastClockMs, uint64_t silentMs) noexcept
{
    const bool startedInSilence = (silentMs >= kRestartLongSilenceMs) && ((static_cast<uint64_t>(senderClockMs) + kStartedGapMs) <= silentMs);
    const bool referenceFromStart = (lastClockMs <= kRestartClockMs) && (silentMs >= kYoungReferenceMs);
    return startedInSilence || referenceFromStart;
}

}  // namespace

CheckResult FrameChecker::check(const sdv::link::Frame& frame, uint64_t nowMs)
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
    const int64_t onTheWayMs = static_cast<int64_t>(nowMs) - static_cast<int64_t>(frame.timestampMs);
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
        } else if (timestampBackwards && believableRestart(frame.timestampMs, nowMs - track.lastAtMs)) {
            result = accepted(Verdict::AcceptedAfterRestart);
        } else {
            return refused(Reject::Old);
        }
    }
    if (track.seen && (result.verdict != Verdict::AcceptedAfterRestart) && ((onTheWayMs - track.quickestMs) > kMaxExtraDelayMs) &&
        referenceExpired(frame.timestampMs, track.lastTimestampMs, nowMs - track.lastAtMs)) {
        result = accepted(Verdict::AcceptedAfterRestart);
    }
    if (!track.seen || (result.verdict == Verdict::AcceptedAfterRestart)) {
        track.quickestMs = onTheWayMs;   // a sender that has just appeared has a clock of its own
        track.driftFromMs = nowMs;
    } else {
        const uint64_t allowanceMs = (nowMs - track.driftFromMs) / kDriftPeriodMs;
        track.quickestMs += static_cast<int64_t>(allowanceMs);
        track.driftFromMs += allowanceMs * kDriftPeriodMs;
        if (onTheWayMs < track.quickestMs) {
            track.quickestMs = onTheWayMs;
        } else if ((onTheWayMs - track.quickestMs) > kMaxExtraDelayMs) {
            return refused(Reject::Late);
        }
    }
    track.seen = true;
    track.lastCounter = frame.counter;
    track.lastTimestampMs = frame.timestampMs;
    track.lastAtMs = nowMs;
    return result;
}

}  // namespace sdv::core
