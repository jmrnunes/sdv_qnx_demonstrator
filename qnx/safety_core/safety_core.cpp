#include "safety_core.hpp"

namespace sdv::core {

namespace {

/* Counters have one writer, so a load and a store are enough and are cheaper than a read-modify-write. */
void increment(std::atomic<uint64_t>& counter, uint64_t amount = 1U) noexcept
{
    counter.store(counter.load(std::memory_order_relaxed) + amount, std::memory_order_relaxed);
}

Reject fromDecode(sdv::link::DecodeStatus status) noexcept
{
    using sdv::link::DecodeStatus;
    switch (status) {
        case DecodeStatus::TooShort: return Reject::DecodeTooShort;
        case DecodeStatus::TooLong: return Reject::DecodeTooLong;
        case DecodeStatus::BadEncoding: return Reject::DecodeBadEncoding;
        case DecodeStatus::BadLength: return Reject::DecodeBadLength;
        case DecodeStatus::BadCrc: return Reject::DecodeBadCrc;
        case DecodeStatus::BadVersion: return Reject::DecodeBadVersion;
        case DecodeStatus::BadChannel: return Reject::DecodeBadChannel;
        case DecodeStatus::Ok: break;
    }
    return Reject::DecodeBadEncoding;   // not reachable: Ok is never a rejection
}

}  // namespace

void SafetyCore::count(Reject reason) noexcept
{
    increment(shared_.counters.rejected[static_cast<size_t>(reason)]);
}

/* The vehicle's frame carries three parts; the first byte says which are usable. A part that is not is left as it was, so that it ages like a message that did not come. */
void SafetyCore::publishVehicle(const sdv::link::Frame& frame, uint64_t nowMs) noexcept
{
    const uint8_t parts = frame.payload[0];
    if ((parts & kPartState) != 0U) {
        const uint8_t* const data = &frame.payload[kVehicleStateOffset];
        VehicleState state;
        state.counter = frame.counter;
        state.timestampMs = frame.timestampMs;
        for (size_t corner = 0U; corner < state.cornerMm.size(); ++corner) {
            state.cornerMm[corner] = sdv::link::getLe16(&data[corner * 2U]);
        }
        state.speedMmPerS = sdv::link::getLe16(&data[8]);
        state.flags = data[10];
        put(&Region::vehicle, state, nowMs);
    }
    if ((parts & kPartMotion) != 0U) {
        const uint8_t* const data = &frame.payload[kVehicleMotionOffset];
        MotionState motion;
        motion.counter = frame.counter;
        motion.timestampMs = frame.timestampMs;
        motion.validity = data[0];
        for (size_t axis = 0U; axis < 3U; ++axis) {
            motion.accelCmPerS2[axis] = static_cast<int16_t>(sdv::link::getLe16(&data[1U + (axis * 2U)]));
            motion.rateDeciDegPerS[axis] = static_cast<int16_t>(sdv::link::getLe16(&data[7U + (axis * 2U)]));
        }
        motion.rollDeciDeg = static_cast<int16_t>(sdv::link::getLe16(&data[13]));
        motion.pitchDeciDeg = static_cast<int16_t>(sdv::link::getLe16(&data[15]));
        motion.frontSteerDeciDeg = static_cast<int16_t>(sdv::link::getLe16(&data[17]));
        put(&Region::motion, motion, nowMs);
    }
    if ((parts & kPartDrive) != 0U) {
        const uint8_t* const data = &frame.payload[kVehicleDriveOffset];
        DriveState drive;
        drive.counter = frame.counter;
        drive.timestampMs = frame.timestampMs;
        drive.gear = data[0];
        drive.motorRpm = sdv::link::getLe16(&data[1]);
        drive.batteryPct = data[3];
        drive.motorTempC = data[4];
        drive.lights = data[5];
        drive.warnings = data[6];
        put(&Region::drive, drive, nowMs);
    }
}

void SafetyCore::publishFrame(const sdv::link::Frame& frame, uint64_t nowMs) noexcept
{
    if (frame.type == kTypeVehicle) {
        publishVehicle(frame, nowMs);
    } else if (frame.type == kTypeRemoteDemands) {
        RemoteDemands demands;
        demands.counter = frame.counter;
        demands.timestampMs = frame.timestampMs;
        demands.throttlePct = frame.payload[0];
        demands.brakePct = frame.payload[1];
        demands.steeringPct = static_cast<int8_t>(frame.payload[2]);
        demands.gearRequest = frame.payload[3];
        demands.buttons = frame.payload[4];
        demands.trimPct = static_cast<int8_t>(frame.payload[5]);
        put(&Region::remote, demands, nowMs);
    } else {   // kTypeGatewayStatus: the checker lets nothing else through
        GatewayStatus status;
        status.counter = frame.counter;
        status.timestampMs = frame.timestampMs;
        status.queued = sdv::link::getLe32(&frame.payload[0]);
        status.droppedQueueFull = sdv::link::getLe32(&frame.payload[4]);
        status.droppedUsbFull = sdv::link::getLe32(&frame.payload[8]);
        status.framesFromPi = sdv::link::getLe32(&frame.payload[12]);
        status.framesToRadio = sdv::link::getLe32(&frame.payload[16]);
        status.droppedFromPi = sdv::link::getLe32(&frame.payload[20]);
        status.msSinceFromPi = sdv::link::getLe32(&frame.payload[24]);
        status.failsafeSent = sdv::link::getLe32(&frame.payload[28]);
        status.failsafeRefused = sdv::link::getLe32(&frame.payload[32]);
        status.piMissing = sdv::link::getLe32(&frame.payload[36]);
        status.piLongestGapMs = sdv::link::getLe32(&frame.payload[40]);
        status.piLongGaps = sdv::link::getLe32(&frame.payload[44]);
        put(&Region::gateway, status, nowMs);
    }
}

void SafetyCore::feed(uint8_t uncheckedByte, uint64_t nowMs) noexcept
{
    increment(shared_.counters.bytesRead);
    sdv::link::Frame frame;
    const sdv::link::FeedResult result = decoder_.feed(uncheckedByte, frame);
    if (result == sdv::link::FeedResult::Pending) {
        return;
    }
    if (result == sdv::link::FeedResult::Rejected) {
        count(fromDecode(decoder_.lastRejection()));
        return;
    }
    const CheckResult check = checker_.check(frame, nowMs);
    if (check.verdict == Verdict::Refused) {
        count(check.reason);
        return;
    }
    if (check.verdict == Verdict::AcceptedAfterGap) {
        increment(shared_.counters.framesMissing, check.framesMissing);
    } else if (check.verdict == Verdict::AcceptedAfterRestart) {
        increment(shared_.counters.senderRestarts);
    }
    publishFrame(frame, nowMs);
    LastFrame last;
    last.counter = frame.counter;
    last.timestampMs = frame.timestampMs;
    last.testTag = frame.testTag;
    last.unit = frame.unit;
    last.type = frame.type;
    put(&Region::lastFrame, last, nowMs);
#ifdef SDV_FAULT_INJECTION   // development builds only: no test code goes into the production item
    if ((frame.unit == kUnitVehicle) || (frame.unit == kUnitRemote)) {
        publish(shared_.testCode[frame.unit - kUnitVehicle], TestCode{frame.testTag, 0U}, nowMs);
    }
#endif
    increment(shared_.counters.accepted);
}

}  // namespace sdv::core
