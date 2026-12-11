#include "sim_node.hpp"

#include "injected_values.hpp"

namespace sdv::sim {

namespace {

/* What the remote asks for during a test. */
void ask(const sdv::injection::Demands& asked, sdv::link::Frame& demands)
{
    demands.payload[0] = asked.throttlePct;
    demands.payload[1] = asked.brakePct;
    demands.payload[2] = static_cast<uint8_t>(asked.steeringPct);
    demands.payload[3] = asked.gear;
    demands.payload[4] = static_cast<uint8_t>((asked.hazard ? kButtonHazard : 0U) | (asked.rally ? kButtonRally : 0U));
}

}  // namespace

sdv::injection::Observation SimNode::observation() const
{
    sdv::injection::Observation seen;
    seen.throttlePct = lastCommand_.throttlePct;
    seen.brakePct = lastCommand_.brakePct;
    seen.steeringPct = lastCommand_.steeringPct;
    seen.gear = lastCommand_.gear;
    seen.safeState = (lastCommand_.flags & kFlagSafeState) != 0U;
    seen.hazard = (lastCommand_.flags & kFlagHazard) != 0U;
    seen.speedMmPerS = vehicle_.speedMmPerS();
    seen.testTag = lastTag_;
    seen.rearDeciDeg = lastCommand_.rearAngleDeciDeg;
    seen.emergencyBraking = (lastCommand_.flags & kFlagEmergencyBraking) != 0U;
    seen.brakingUnavailable = (lastCommand_.flags & kFlagEmergencyUnavailable) != 0U;
    seen.stabilityUnavailable = (lastCommand_.flags & kFlagStabilityUnavailable) != 0U;
    return seen;
}

void SimNode::add(const sdv::link::Frame& frame, uint32_t nowMs, Due& due)
{
    if (injector_.apply(frame, nowMs, due.packets[due.packetCount])) {
        ++due.packetCount;
    }
}

SimNode::Due SimNode::poll(uint32_t nowMs)
{
    Due due;
    if (nowMs - lastPeriodMs_ < kPeriodMs) {
        return due;
    }
    lastPeriodMs_ = nowMs;
    sdv::injection::Inputs inputs;
    const bool scripted = injector_.inputs(nowMs, inputs);

    sdv::link::Frame state = vehicle_.state(nowMs);
    if (scripted) {
        reportFaults(inputs, periodCount_, false, state);
    }
    Motion motion = vehicle_.motion(nowMs);
    if (scripted && (inputs.motion != sdv::injection::Motion::AsModelled)) {
        disturbMotion(inputs, healthy_, vehicle_.frontRad(), periodCount_, motion);
    } else {
        healthy_ = motion;
    }
    ++periodCount_;
    sdv::link::Frame vehicleNow = vehicleFrame(state, motionFrame(motion, nowMs), vehicle_.drive(nowMs), kPartsAll);   // one frame, everything the vehicle has to say
    vehicleNow.counter = vehicleCounter_++;   // the counters go on even when the injector holds a frame back: the receiver then sees what is missing
    add(vehicleNow, nowMs, due);

    sdv::link::Frame demands = remoteDemands(nowMs);
    if (scripted) {
        ask(inputs.demands, demands);
    }
    demands.counter = remoteCounter_++;
    add(demands, nowMs, due);
    return due;
}

bool SimNode::accept(const uint8_t* uncheckedRaw, size_t uncheckedSize, uint32_t nowMs)
{
    sdv::link::Frame frame;   // the simulated vehicle checks what it receives, as the real one will
    DriveCommand command;
    if (sdv::link::decodeRaw(uncheckedRaw, uncheckedSize, frame) != sdv::link::DecodeStatus::Ok || !readDriveCommand(frame, command)) {
        return false;
    }
    lastCommand_ = command;
    lastTag_ = frame.testTag;
    vehicle_.command(command, nowMs);
    return true;
}

}  // namespace sdv::sim
