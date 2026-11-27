#include "sim_node.hpp"

namespace sdv::sim {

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

    sdv::link::Frame state = vehicle_.state(nowMs);
    state.counter = vehicleCounter_++;   // the counters go on even when the injector holds a frame back: the receiver then sees what is missing
    add(state, nowMs, due);

    sdv::link::Frame demands = remoteDemands(nowMs);
    demands.counter = remoteCounter_++;
    add(demands, nowMs, due);

    if ((periodCount_++ % 2U) == 0U) {
        sdv::link::Frame drive = vehicle_.drive(nowMs);
        drive.counter = vehicleCounter_++;
        add(drive, nowMs, due);
    }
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
    vehicle_.command(command, nowMs);
    return true;
}

}  // namespace sdv::sim
