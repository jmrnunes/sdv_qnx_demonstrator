/* Native test of the safety core's receive logic (qnx/safety_core/README.md). Prints PASS or FAIL for each check and exits 1 on any failure.
 * The frames are built with the link code, which the link tests check against an independent implementation, so what is tested here is the core's
 * own part: the pairing and type rules, the counter and timestamp rules, the publishing and the counters. */
#include <cstdint>
#include <iostream>
#include <new>
#include <optional>
#include <string>
#include <vector>

#include "frame.hpp"
#include "agent_logic.hpp"
#include "control_logic.hpp"
#include "fault_report.hpp"
#include "frame_checker.hpp"
#include "injector.hpp"
#include "relay_rx.hpp"
#include "runner.hpp"
#include "sim_node.hpp"
#include "safety_core.hpp"
#include "sim_signals.hpp"
#include "vehicle_state.hpp"

using namespace sdv::core;
using sdv::link::Frame;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    if (!ok) {
        ++failures;
    }
}

Frame vehicleFrame(uint32_t counter, uint32_t timestampMs, uint16_t speedMmPerS = 500U, uint16_t testTag = 0U)
{
    Frame f;
    f.testTag = testTag;
    f.unit = kUnitVehicle;
    f.type = kTypeVehicleState;
    f.counter = counter;
    f.timestampMs = timestampMs;
    f.length = static_cast<uint8_t>(kVehicleStateLength);
    for (size_t corner = 0; corner < 4; ++corner) {
        sdv::link::putLe16(&f.payload[corner * 2U], static_cast<uint16_t>(1000U + corner));
    }
    sdv::link::putLe16(&f.payload[8], speedMmPerS);
    f.payload[10] = 1U;
    return f;
}

Frame gatewayFrame(uint32_t counter, uint32_t timestampMs)
{
    Frame f;
    f.unit = kUnitGateway;
    f.type = kTypeGatewayStatus;
    f.counter = counter;
    f.timestampMs = timestampMs;
    f.length = static_cast<uint8_t>(kGatewayStatusLength);
    sdv::link::putLe32(&f.payload[0], 7U);
    sdv::link::putLe32(&f.payload[4], 8U);
    sdv::link::putLe32(&f.payload[8], 9U);
    sdv::link::putLe32(&f.payload[12], 100U);
    sdv::link::putLe32(&f.payload[16], 99U);
    sdv::link::putLe32(&f.payload[20], 1U);
    sdv::link::putLe32(&f.payload[24], 42U);
    return f;
}

bool is(const CheckResult& r, Verdict verdict, Reject reason = Reject::Count)
{
    return (r.verdict == verdict) && ((verdict != Verdict::Refused) || (r.reason == reason));
}

/* Feeds one raw frame, as the gateway puts it on the cable, to the core. */
void sendPacket(SafetyCore& core, const sdv::injection::Packet& packet, uint64_t nowMs)
{
    uint8_t wire[sdv::link::kMaxWireSize];
    const size_t size = sdv::link::wrapWire(packet.bytes.data(), packet.size, wire, sizeof(wire));
    for (size_t i = 0; i < size; ++i) {
        core.feed(wire[i], nowMs);
    }
}

/* Feeds the wire bytes of one frame to the core. */
void send(SafetyCore& core, const Frame& frame, uint64_t nowMs = 1000U)
{
    uint8_t wire[sdv::link::kMaxWireSize];
    const size_t size = sdv::link::encodeWire(frame, wire, sizeof(wire));
    for (size_t i = 0; i < size; ++i) {
        core.feed(wire[i], nowMs);
    }
}

uint64_t rejected(const Region& region, Reject reason)
{
    return region.counters.rejected[static_cast<size_t>(reason)].load();
}

void testChecker()
{
    FrameChecker checker;
    check(is(checker.check(vehicleFrame(10, 1000)), Verdict::Accepted), "checker: the first frame of a unit is accepted");
    check(is(checker.check(vehicleFrame(11, 1010)), Verdict::Accepted), "checker: counter + 1 is accepted");
    CheckResult gap = checker.check(vehicleFrame(15, 1050));
    check(is(gap, Verdict::AcceptedAfterGap) && (gap.framesMissing == 3U), "checker: a gap is accepted and says how many frames are missing (3)");
    check(is(checker.check(vehicleFrame(15, 1050)), Verdict::Refused, Reject::Repeated), "checker: the same counter again is refused as repeated");
    check(is(checker.check(vehicleFrame(14, 1060)), Verdict::Refused, Reject::Old), "checker: a lower counter with a later timestamp is refused as old");
    check(is(checker.check(vehicleFrame(16, 1000)), Verdict::Refused, Reject::TimestampBackwards), "checker: a higher counter with an earlier timestamp is refused");
    check(is(checker.check(vehicleFrame(16, 1060)), Verdict::Accepted), "checker: a refused frame left the tracking unchanged (16 follows 15)");
    check(is(checker.check(vehicleFrame(1, 40)), Verdict::AcceptedAfterRestart), "checker: both counter and timestamp lower is a restart of the sender");
    check(is(checker.check(vehicleFrame(2, 50)), Verdict::Accepted), "checker: after a restart the tracking starts again from the new frame");

    FrameChecker other;
    Frame wrongUnit = vehicleFrame(1, 10);
    wrongUnit.unit = 5;
    check(is(other.check(wrongUnit), Verdict::Refused, Reject::UnknownUnit), "checker: a unit that is not paired is refused");
    Frame testChannel = vehicleFrame(1, 10);
    testChannel.channel = sdv::link::Channel::Test;
    check(is(other.check(testChannel), Verdict::Refused, Reject::TestChannel), "checker: a test channel frame is refused");
    Frame wrongType = vehicleFrame(1, 10);
    wrongType.type = 99;
    check(is(other.check(wrongType), Verdict::Refused, Reject::UnknownType), "checker: a type the unit does not send is refused");
    Frame vehicleSendingGatewayType = vehicleFrame(1, 10);
    vehicleSendingGatewayType.type = kTypeGatewayStatus;
    check(is(other.check(vehicleSendingGatewayType), Verdict::Refused, Reject::UnknownType), "checker: the vehicle sending the gateway's type is refused");
    Frame wrongLength = vehicleFrame(1, 10);
    wrongLength.length = 10;
    check(is(other.check(wrongLength), Verdict::Refused, Reject::BadLength), "checker: a payload of the wrong length is refused");
    check(is(other.check(vehicleFrame(1, 10)), Verdict::Accepted), "checker: none of those refusals started the tracking of the unit");

    FrameChecker units;
    units.check(vehicleFrame(100, 5000));
    check(is(units.check(gatewayFrame(1, 100)), Verdict::Accepted), "checker: the gateway's counters are tracked apart from the vehicle's");
}

void testCore()
{
    static Region region;
    initialise(region);
    check(looksValid(region), "region: initialised with magic, version and size");
    SafetyCore core(region);

    VehicleState state;
    uint64_t at = 0;
    check(!readConsistent(region.vehicle, state, at), "region: nothing to read before the first frame");

    send(core, vehicleFrame(1, 100, 1234, 77U), 5000U);
    LastFrame last;
    check(readConsistent(region.lastFrame, last, at) && (last.unit == kUnitVehicle) && (last.type == kTypeVehicleState) && (last.counter == 1U) && (last.timestampMs == 100U) && (last.testTag == 77U),
          "core: the last accepted frame is published with its unit, type, counter, sender time and test tag (what the auditor joins to an injection record)");
    check(readConsistent(region.vehicle, state, at) && (state.counter == 1U) && (state.speedMmPerS == 1234U) && (state.cornerMm[3] == 1003U) && (state.flags == 1U) &&
              (at == 5000U),
          "core: an accepted vehicle frame is published with its values and the host time");
    send(core, gatewayFrame(1, 100), 5100U);
    GatewayStatus gateway;
    check(readConsistent(region.gateway, gateway, at) && (gateway.queued == 7U) && (gateway.droppedQueueFull == 8U) && (gateway.droppedUsbFull == 9U) && (gateway.framesFromPi == 100U) &&
              (gateway.framesToRadio == 99U) && (gateway.droppedFromPi == 1U) && (gateway.msSinceFromPi == 42U) && (at == 5100U),
          "core: the gateway's status frame (28 bytes, with the Pi-to-radio counters) goes to its own slot");

    send(core, vehicleFrame(1, 100, 9999));
    readConsistent(region.vehicle, state, at);
    check((rejected(region, Reject::Repeated) == 1U) && (state.speedMmPerS == 1234U), "core: a repeated frame is counted and does not change the published state");

    for (int i = 0; i < 1000; ++i) {
        send(core, vehicleFrame(1, 100, 4321));
    }
    readConsistent(region.vehicle, state, at);
    check((rejected(region, Reject::Repeated) == 1001U) && (state.speedMmPerS == 1234U) && (region.counters.accepted.load() == 2U),
          "core: 1000 more repeats (the driver overflow seen on the Pi) change nothing but the count");

    send(core, vehicleFrame(5, 140, 2222));
    readConsistent(region.vehicle, state, at);
    check((region.counters.framesMissing.load() == 3U) && (state.counter == 5U), "core: a gap is counted (3 frames missing) and the new state is published");

    Frame damaged = vehicleFrame(6, 150);
    uint8_t wire[sdv::link::kMaxWireSize];
    const size_t size = sdv::link::encodeWire(damaged, wire, sizeof(wire));
    wire[6] ^= 0x10U;   // one flipped bit inside the frame
    for (size_t i = 0; i < size; ++i) {
        core.feed(wire[i], 6000U);
    }
    readConsistent(region.vehicle, state, at);
    check((rejected(region, Reject::DecodeBadCrc) + rejected(region, Reject::DecodeBadEncoding) + rejected(region, Reject::DecodeBadLength) == 1U) && (state.counter == 5U),
          "core: a frame with a flipped bit is refused by the link layer, counted, and not published");
    send(core, vehicleFrame(7, 160));
    readConsistent(region.vehicle, state, at);
    check((state.counter == 7U) && (region.counters.framesMissing.load() == 4U), "core: the next good frame is accepted (the damaged one counts as one frame missing)");

    for (uint32_t i = 0; i < 3000U; ++i) {   // noise without structure
        core.feed(static_cast<uint8_t>((i * 2654435761U) >> 24), 7000U);
    }
    send(core, vehicleFrame(8, 170));   // the noise has no delimiter at its end, so this frame joins it and is lost with it: a frame costs only itself
    readConsistent(region.vehicle, state, at);
    check(state.counter == 7U, "core: after 3000 bytes of noise the first frame is lost with it (no delimiter between them)");
    send(core, vehicleFrame(9, 180));
    readConsistent(region.vehicle, state, at);
    check((state.counter == 9U) && (region.counters.framesMissing.load() == 5U), "core: the frame after that is accepted, and the lost frame 8 is counted as missing (5 in all)");

    send(core, vehicleFrame(1, 20));
    check(region.counters.senderRestarts.load() == 1U, "core: a restart of the sender is counted");

    Region torn;
    initialise(torn);
    publish(torn.vehicle, VehicleState{}, 1U);
    torn.vehicle.sequence.store(torn.vehicle.sequence.load() + 1U);   // the writer is in the middle of a write
    check(!readConsistent(torn.vehicle, state, at), "region: a reader refuses a slot that is being written");

    check(std::string(rejectName(Reject::Repeated)) != "?" && std::string(rejectName(Reject::DecodeBadCrc)) != "?", "reject names are defined");
}


/* A region with a vehicle, a drive state and a remote, all published at `atMs`. */
Region& fixture(uint64_t atMs, uint8_t throttle, uint8_t brake, int8_t steering, uint8_t gearRequest, uint8_t buttons, uint16_t speedMmPerS, uint8_t vehicleGear)
{
    static Region region;
    new (&region) Region();
    initialise(region);
    VehicleState v;
    v.speedMmPerS = speedMmPerS;
    publish(region.vehicle, v, atMs);
    DriveState d;
    d.gear = vehicleGear;
    publish(region.drive, d, atMs);
    RemoteDemands r;
    r.throttlePct = throttle;
    r.brakePct = brake;
    r.steeringPct = steering;
    r.gearRequest = gearRequest;
    r.buttons = buttons;
    publish(region.remote, r, atMs);
    return region;
}

void testControl()
{
    Decision d = decide(fixture(10000, 90, 0, 10, 'D', 0, 0, 'P'), 10100);
    check((d.mode == CommandMode::Normal) && (d.command.throttlePct == kMaxThrottlePct) && (d.command.brakePct == 0U) && (d.command.steeringPct == 10) && (d.command.gear == 'D') &&
              (d.command.flags == 0U),
          "control: current demands pass; the throttle is limited to its maximum; a gear change is allowed at a standstill");
    d = decide(fixture(10000, 50, 20, 0, 'D', 0, 0, 'D'), 10100);
    check((d.command.throttlePct == 0U) && (d.command.brakePct == 20U), "control: a brake demand takes the throttle away");
    d = decide(fixture(10000, 40, 0, 0, 'R', 0, 500, 'D'), 10100);
    check(d.command.gear == 'D', "control: a gear change is not passed on while the vehicle moves");
    d = decide(fixture(10000, 0, 0, 127, 'D', 0, 0, 'D'), 10100);
    const Decision left = decide(fixture(10000, 0, 0, -128, 'D', 0, 0, 'D'), 10100);
    check((d.command.steeringPct == 100) && (left.command.steeringPct == -100), "control: steering is limited to -100 .. +100");
    d = decide(fixture(10000, 0, 0, 0, 'X', 0, 0, 'N'), 10100);
    check(d.command.gear == 'N', "control: a gear request that is not a gear is ignored");
    d = decide(fixture(10000, 0, 0, 0, 'D', 0x01, 0, 'D'), 10100);
    check((d.command.flags & kFlagHazard) != 0U && (d.command.flags & kFlagSafeState) == 0U, "control: the hazard button is passed on, and is not the safe state");

    Region& stale = fixture(10000, 60, 0, 0, 'D', 0, 0, 'D');
    VehicleState v;
    v.speedMmPerS = 0;
    publish(stale.vehicle, v, 10550);
    DriveState dr;
    dr.gear = 'D';
    publish(stale.drive, dr, 10550);
    d = decide(stale, 10600);   // the remote is 600 ms old
    check((d.mode == CommandMode::RemoteStale) && (d.command.throttlePct == 0U) && (d.command.brakePct == kSafeStateBrakePct) &&
              ((d.command.flags & (kFlagHazard | kFlagSafeState)) == (kFlagHazard | kFlagSafeState)) && (d.command.gear == 'D'),
          "control: a remote older than 500 ms puts the command in the safe state (no throttle, brake, hazard lights), gear unchanged");
    d = decide(fixture(10000, 60, 0, 0, 'D', 0, 0, 'D'), 10600);
    check(d.mode == CommandMode::VehicleStale && d.command.throttlePct == 0U && d.command.brakePct == kSafeStateBrakePct && d.command.gear == kGearKeep,
          "control: a vehicle state older than 500 ms gives the same safe state; its old speed does not count as a standstill");
    Region empty;
    initialise(empty);
    d = decide(empty, 10000);
    check(d.mode == CommandMode::VehicleStale && d.command.brakePct == kSafeStateBrakePct && d.command.gear == kGearKeep,
          "control: nothing received yet is the safe state, and no gear is commanded");
    d = decide(fixture(10000, 60, 0, 0, 'D', 0, 0, 'D'), 9000);
    check(d.mode == CommandMode::VehicleStale, "control: a state stamped in the future of the clock is not trusted as current");
}

/* The gear in the safe state: Park must never be commanded to a vehicle that may be moving. The region's states are published at 10000, the vehicle state is
 * renewed at 10550 with `speedMmPerS`, and the core decides at 10600, when the drive state is 600 ms old (or was never received). */
uint8_t gearWithoutDriveState(uint16_t speedMmPerS, bool everReceived)
{
    static Region region;
    new (&region) Region();
    initialise(region);
    if (everReceived) {
        DriveState drive;
        drive.gear = 'D';
        publish(region.drive, drive, 10000);
    }
    VehicleState vehicle;
    vehicle.speedMmPerS = speedMmPerS;
    publish(region.vehicle, vehicle, 10550);
    return decide(region, 10600).command.gear;
}

void testSafeStateGear()
{
    check((gearWithoutDriveState(800, true) == kGearKeep) && (gearWithoutDriveState(kStandstillMmPerS + 1U, true) == kGearKeep),
          "gear: the drive state lost while the vehicle moves: Park is not commanded, no gear is");
    check(gearWithoutDriveState(800, false) == kGearKeep, "gear: moving and no drive state ever received (the core restarted): no gear is commanded");
    check((gearWithoutDriveState(0, true) == 'P') && (gearWithoutDriveState(kStandstillMmPerS, false) == 'P'),
          "gear: the gear not known and a current speed at standstill: Park");

    Region& region = fixture(10000, 60, 0, 0, 'D', 0, 800, 'D');
    DriveState drive;
    drive.gear = 'D';
    publish(region.drive, drive, 10550);
    const Decision d = decide(region, 10600);   // the speed and the remote are 600 ms old, the drive state is current
    check((d.mode == CommandMode::VehicleStale) && (d.command.gear == 'D'), "gear: a current drive state keeps its gear, whatever is known of the speed");
}

/* The driver in a safe state. The region's states are published at 10000, those that stay current are renewed at 10550 and the core decides at 10600, so that
 * every source not renewed is 600 ms old. */
Decision decideRenewing(bool remoteCurrent, bool driveCurrent, bool vehicleCurrent, uint8_t brake, int8_t steering)
{
    Region& region = fixture(10000, 50, brake, steering, 'D', 0, 800, 'D');
    if (remoteCurrent) {
        RemoteDemands remote;
        remote.throttlePct = 50;
        remote.brakePct = brake;
        remote.steeringPct = steering;
        publish(region.remote, remote, 10550);
    }
    if (driveCurrent) {
        DriveState drive;
        drive.gear = 'D';
        publish(region.drive, drive, 10550);
    }
    if (vehicleCurrent) {
        VehicleState vehicle;
        vehicle.speedMmPerS = 800;
        publish(region.vehicle, vehicle, 10550);
    }
    return decide(region, 10600);
}

void testSafeStateDriver()
{
    Decision d = decideRenewing(true, false, true, 100, 60);
    check((d.mode == CommandMode::VehicleStale) && (d.command.brakePct == 100U) && (d.command.steeringPct == 60),
          "safe state: with the drive state lost and the driver's demands current, their full brake and their steering are passed on");
    check((d.command.throttlePct == 0U) && (d.command.flags == (kFlagHazard | kFlagSafeState)), "safe state: the throttle stays removed and the hazard lights on");
    d = decideRenewing(true, true, false, 70, -40);
    check((d.mode == CommandMode::VehicleStale) && (d.command.brakePct == 70U) && (d.command.steeringPct == -40),
          "safe state: the same with the vehicle's speed lost");
    d = decideRenewing(true, false, false, 10, -128);
    check((d.command.brakePct == kSafeStateBrakePct) && (d.command.steeringPct == -100),
          "safe state: a brake demand below the safe state's brake does not lower it; steering is still limited");
    d = decideRenewing(true, false, false, 200, 0);
    check(d.command.brakePct == 100U, "safe state: a brake demand is limited to 100 %");
    d = decideRenewing(false, true, true, 100, 60);
    check((d.mode == CommandMode::RemoteStale) && (d.command.brakePct == kSafeStateBrakePct) && (d.command.steeringPct == 0),
          "safe state: an old brake and steering demand is not used: the safe state's brake, steering centred");
}

void testCommandFrame()
{
    DriveCommand command;
    command.throttlePct = 55;
    command.brakePct = 0;
    command.steeringPct = -37;
    command.gear = 'D';
    command.flags = kFlagHazard;
    uint8_t wire[sdv::link::kMaxWireSize];
    const size_t size = encodeCommand(command, 77U, 123456U, wire, sizeof(wire));
    sdv::link::StreamDecoder decoder;
    Frame frame;
    sdv::link::FeedResult result = sdv::link::FeedResult::Pending;
    for (size_t i = 0; i < size; ++i) {
        result = decoder.feed(wire[i], frame);
    }
    sdv::sim::DriveCommand read;
    check((size > 0U) && (result == sdv::link::FeedResult::Frame) && (frame.unit == kUnitCore) && (frame.type == kTypeDriveCommand) && (frame.counter == 77U) && (frame.timestampMs == 123456U) &&
              sdv::sim::readDriveCommand(frame, read) && (read.throttlePct == 55U) && (read.steeringPct == -37) && (read.gear == 'D') && (read.flags == kFlagHazard),
          "command: the drive command frame decodes (unit 3, type 4) and the simulated vehicle reads the same values");
    check((kUnitCore == sdv::sim::kUnitCore) && (kTypeDriveCommand == sdv::sim::kTypeDriveCommand) && (kDriveCommandLength == sdv::sim::kDriveCommandLength) && (kFlagHazard == sdv::sim::kFlagHazard) &&
              (kFlagSafeState == sdv::sim::kFlagSafeState),
          "command: the core and the simulator agree on the unit, type, length and flags");
}

void testSimVehicle()
{
    sdv::sim::SimVehicle vehicle;
    Frame drive = vehicle.drive(1000);
    check(vehicle.inOwnSafeState() && ((drive.payload[5] & (sdv::sim::kLightHazard | sdv::sim::kLightBrake)) == (sdv::sim::kLightHazard | sdv::sim::kLightBrake)),
          "vehicle model: with no command it is in its own safe state (brake lamp and hazard lights)");
    sdv::sim::DriveCommand go;
    go.throttlePct = 50;
    go.gear = 'D';
    uint32_t t = 1000;
    for (; t < 3000; t += 50) {
        vehicle.command(go, t);
    }
    check((vehicle.gear() == 'D') && (vehicle.speedMmPerS() == 750U) && !vehicle.inOwnSafeState(), "vehicle model: 50 % throttle gives 750 mm/s after a second or two; the gear changed at standstill");
    sdv::sim::DriveCommand reverse = go;
    reverse.gear = 'R';
    vehicle.command(reverse, t);
    check(vehicle.gear() == 'D', "vehicle model: a gear change while moving is refused");
    sdv::sim::DriveCommand stop;
    stop.brakePct = 50;
    stop.gear = 'D';
    for (uint32_t end = t + 1500; t < end; t += 50) {
        vehicle.command(stop, t);
    }
    check(vehicle.speedMmPerS() == 0U, "vehicle model: 50 % brake stops it within 1.5 s (1000 mm/s squared)");
    sdv::sim::DriveCommand keep = stop;
    keep.gear = kGearKeep;
    vehicle.command(keep, t);
    check(vehicle.gear() == 'D', "vehicle model: a command with no gear leaves the engaged one, also at standstill");
    vehicle.command(go, t);
    for (uint32_t end = t + 1500; t < end; t += 50) {
        vehicle.command(go, t);
    }
    const uint16_t before = vehicle.speedMmPerS();
    const Frame silent = vehicle.drive(t + 700);   // no command for 700 ms
    check((before == 750U) && vehicle.inOwnSafeState() && (vehicle.speedMmPerS() < before) && ((silent.payload[5] & sdv::sim::kLightHazard) != 0U),
          "vehicle model: commands that stop arriving put it in its own safe state: it brakes by itself and shows its hazard lights");
}

void testRelay()
{
    sdv::esp32::UsbFrameAssembler assembler;
    DriveCommand command;
    command.throttlePct = 10;
    command.gear = 'D';
    uint8_t wire[sdv::link::kMaxWireSize];
    const size_t size = encodeCommand(command, 1U, 10U, wire, sizeof(wire));
    sdv::esp32::UsbFrameAssembler::Frame got;
    size_t frames = 0;
    for (int copy = 0; copy < 2; ++copy) {
        for (size_t i = 0; i < size; ++i) {
            const auto f = assembler.feed(wire[i]);
            if (f.uncheckedSize > 0) {
                ++frames;
                got = f;
            }
        }
    }
    Frame decoded;
    check((frames == 2U) && (sdv::link::decodeRaw(got.uncheckedRaw, got.uncheckedSize, decoded) == sdv::link::DecodeStatus::Ok) && (decoded.type == kTypeDriveCommand),
          "relay: two frames back to back come out as two raw frames that decode");
    check(assembler.feed(0).uncheckedSize == 0U && assembler.droppedMalformed() == 0U, "relay: repeated delimiters carry nothing and are not counted");
    sdv::esp32::UsbFrameAssembler::Frame none = assembler.feed(0x05);
    none = assembler.feed(0x01);
    none = assembler.feed(0x00);
    check((none.uncheckedSize == 0U) && (assembler.droppedMalformed() == 1U), "relay: bytes that COBS cannot unwrap are dropped and counted");
    for (int i = 0; i < 200; ++i) {
        assembler.feed(0x11);
    }
    none = assembler.feed(0x00);
    check((none.uncheckedSize == 0U) && (assembler.droppedMalformed() == 2U), "relay: 200 bytes without a delimiter cannot overflow it; the frame is dropped and counted");
    frames = 0;
    for (size_t i = 0; i < size; ++i) {
        frames += (assembler.feed(wire[i]).uncheckedSize > 0U) ? 1U : 0U;
    }
    check(frames == 1U, "relay: the next good frame is passed on");
}

/* The sender both firmwares use (esp32/common/sim_node.hpp): when its frames are due, how they are counted and what it takes from the radio. */
void testSimNode()
{
    sdv::sim::SimNode node;
    size_t perType[4] = {};
    bool countersInOrder = true;
    bool onlyOnPeriod = true;
    uint32_t nextVehicle = 0;
    uint32_t nextRemote = 0;
    for (uint32_t nowMs = 0; nowMs <= 1000U; ++nowMs) {
        const sdv::sim::SimNode::Due due = node.poll(nowMs);
        onlyOnPeriod = onlyOnPeriod && ((due.packetCount == 0U) || ((nowMs % sdv::sim::SimNode::kPeriodMs) == 0U));
        for (size_t i = 0; i < due.packetCount; ++i) {
            Frame f;
            if (sdv::link::decodeRaw(due.packets[i].bytes.data(), due.packets[i].size, f) != sdv::link::DecodeStatus::Ok) {
                countersInOrder = false;
                continue;
            }
            ++perType[f.type];
            uint32_t& next = (f.unit == kUnitRemote) ? nextRemote : nextVehicle;
            countersInOrder = countersInOrder && (f.counter == next++) && (f.timestampMs == nowMs);
        }
    }
    check(onlyOnPeriod && (perType[kTypeVehicleState] == 20U) && (perType[kTypeRemoteDemands] == 20U) && (perType[kTypeVehicleDrive] == 10U),
          "sim node: polled every millisecond for 1 s it sends 20 vehicle states, 20 remote demands and 10 drive states, only when a period ends");
    check(countersInOrder, "sim node: one counter for the vehicle's two types and one for the remote, in order, each frame stamped with the time it was made");

    uint8_t raw[sdv::link::kMaxRawSize];
    sdv::sim::DriveCommand command;
    command.throttlePct = 60;
    command.gear = 'D';
    Frame frame = sdv::sim::driveCommandFrame(command);
    size_t size = sdv::link::encodeRaw(frame, raw, sizeof(raw));
    check(node.vehicle().inOwnSafeState() && node.accept(raw, size, 1000U) && (node.vehicle().gear() == 'D') && (node.lastCommand().throttlePct == 60U),
          "sim node: a drive command that arrives is obeyed and kept");
    raw[size - 1U] ^= 0x01U;
    check(!node.accept(raw, size, 1010U), "sim node: a damaged command is left alone");
    frame = sdv::sim::remoteDemands(1020U);
    size = sdv::link::encodeRaw(frame, raw, sizeof(raw));
    check(!node.accept(raw, size, 1020U) && !node.accept(raw, 0U, 1020U), "sim node: a frame that is no drive command, and an empty packet, are left alone");
}

/* The whole loop in one process: the simulated vehicle and remote send frames, the core receives them and decides, its commands go through the gateway's
 * assembler and are taken by the simulated vehicle, whose speed follows. */
void testClosedLoop()
{
    static Region region;
    initialise(region);
    SafetyCore core(region);
    sdv::sim::SimNode node;
    sdv::esp32::UsbFrameAssembler relay;
    uint32_t commandCounter = 0;
    uint16_t topSpeed = 0;
    bool safeStateAfterStart = false;
    uint64_t commandsSent = 0;
    for (uint32_t nowMs = 50U; nowMs <= 30000U; nowMs += 50U) {
        const sdv::sim::SimNode::Due due = node.poll(nowMs);
        for (size_t i = 0; i < due.packetCount; ++i) {
            sendPacket(core, due.packets[i], nowMs);
        }
        const Decision decision = decide(region, nowMs);   // the core's side: every 50 ms
        uint8_t wire[sdv::link::kMaxWireSize];
        const size_t size = encodeCommand(decision.command, commandCounter++, nowMs, wire, sizeof(wire));
        ++commandsSent;
        for (size_t i = 0; i < size; ++i) {   // through the gateway to the vehicle
            const auto f = relay.feed(wire[i]);
            if (f.uncheckedSize > 0U) {
                node.accept(f.uncheckedRaw, f.uncheckedSize, nowMs);
            }
        }
        topSpeed = (node.vehicle().speedMmPerS() > topSpeed) ? node.vehicle().speedMmPerS() : topSpeed;
        if ((nowMs > 1000U) && node.vehicle().inOwnSafeState()) {
            safeStateAfterStart = true;
        }
    }
    uint64_t refusals = 0;
    for (size_t i = 0; i < kRejectCount; ++i) {
        refusals += region.counters.rejected[i].load();
    }
    check((refusals == 0U) && (region.counters.framesMissing.load() == 0U), "closed loop: 30 s, nothing refused and nothing missing on the way in");
    check(!safeStateAfterStart && (commandsSent == 600U), "closed loop: after the first second the vehicle is never in its own safe state: the commands arrive in time");
    check(topSpeed > 300U, "closed loop: once the remote asks for Drive and throttle, the vehicle's speed follows the commands the core sent back");
}

/* How the loop of runTests() distorts what the sender hears, to see that the runner can fail a test. */
enum class Hearing : uint8_t {
    AsSent,          // the core's commands as they are
    NeverSafe,       // the safe-state flag never arrives: a core that does not react
    AlwaysSafeAfter, // after the first safe state the flag stays set: a core that does not come back
    Nothing,         // no command arrives
    StopDuringTest,  // commands stop 5 s into the run
    Standing,        // the vehicle is heard as standing still
    NoAgent          // nothing in the Pi carries out faults or reports them
};

struct Run {
    std::vector<sdv::injection::Event> events;   // every event of the runner, in order
    std::vector<uint32_t> atMs;                  // when each came
    uint64_t refused[kRejectCount] = {};
    uint64_t missing = 0;
    uint64_t restarts = 0U;
    std::vector<uint16_t> codes;                 // the test codes read from the region, each change
    const sdv::injection::Event* finished(uint16_t id) const
    {
        for (const sdv::injection::Event& e : events) {
            if ((e.kind == sdv::injection::EventKind::Finished) && (e.test->id == id)) {
                return &e;
            }
        }
        return nullptr;
    }
    bool done(unsigned passed, unsigned failed, unsigned notRun) const
    {
        return !events.empty() && (events.back().kind == sdv::injection::EventKind::Done) && (events.back().passed == passed) && (events.back().failed == failed) &&
               (events.back().notRun == notRun);
    }
};

/* The whole loop in one process, with the sender's test runner: the sender board's frames reach the real receive checks, the real control logic answers, its
 * commands come back to the simulated vehicle and to the runner. The fault agent's decisions are the real ones (qnx/fault_agent/agent_logic.hpp); what its
 * faults do to the Pi is imitated: a killed core is away for 1.5 s and starts with a fresh region, a load above its priority holds it up for as long as the
 * load lasts, and the false demand is written over the remote's after the core's own write. The selection is given after 1 s; 240 s are simulated. */
Run runTests(sdv::injection::Selection selection, Hearing hearing = Hearing::AsSent)
{
    static Region region;
    new (&region) Region();
    initialise(region);
    std::optional<SafetyCore> core;
    core.emplace(region);
    sdv::sim::SimNode node;
    sdv::injection::Runner runner;
    sdv::esp32::UsbFrameAssembler relay;
    sdv::fault::AgentLogic agent;
    sdv::fault::FaultReport report;
    report.magic.store(sdv::fault::kReportMagic);
    uint32_t awayUntilMs = 0U;
    uint32_t writingUntilMs = 0U;
    bool restart = false;
    Run run;
    uint32_t commandCounter = 0;
    bool stuck = false;
    for (uint32_t nowMs = 10U; nowMs <= 240000U; nowMs += 10U) {
        if (nowMs == 1000U) {
            runner.begin(selection, nowMs);
        }
        const sdv::injection::Event event = runner.poll(node.injector(), nowMs);
        if (event.kind != sdv::injection::EventKind::Nothing) {
            run.events.push_back(event);
            run.atMs.push_back(nowMs);
        }
        const bool coreRuns = nowMs >= awayUntilMs;
        if (coreRuns && restart) {
            restart = false;
            new (&region) Region();
            initialise(region);
            core.emplace(region);
        }
        const sdv::sim::SimNode::Due due = node.poll(nowMs);
        for (size_t i = 0; coreRuns && (i < due.packetCount); ++i) {
            sendPacket(*core, due.packets[i], nowMs);
        }
        const uint16_t code = coreRuns ? activeTestCode(region, nowMs, kStaleAfterMs) : static_cast<uint16_t>(0U);
        if ((code != 0U) && (run.codes.empty() || (run.codes.back() != code))) {
            run.codes.push_back(code);
        }
        if (hearing != Hearing::NoAgent) {
            const sdv::fault::AgentLogic::Step step = agent.poll(code, nowMs);
            if (step.report != 0U) {
                sdv::fault::note(report, step.report, nowMs);
            }
            if (step.start == sdv::injection::PiFault::KillCore) {
                awayUntilMs = nowMs + 1500U;
                restart = true;
            } else if (step.start == sdv::injection::PiFault::LoadAbove) {
                awayUntilMs = nowMs + step.durationMs;
            } else if (step.start == sdv::injection::PiFault::WriteDemand) {
                writingUntilMs = nowMs + step.durationMs;
            }
            RemoteDemands demands;
            uint64_t atMs = 0U;
            if ((nowMs < writingUntilMs) && readConsistent(region.remote, demands, atMs)) {
                demands.throttlePct = sdv::injection::kFalseThrottlePct;
                demands.brakePct = 0U;
                publish(region.remote, demands, nowMs);
            }
        }
        if (((nowMs % 50U) != 0U) || (nowMs < awayUntilMs)) {
            continue;
        }
        const Decision decision = decide(region, nowMs);
        uint8_t wire[sdv::link::kMaxWireSize];
        const size_t size = encodeCommand(decision.command, commandCounter++, nowMs, wire, sizeof(wire), sdv::fault::noted(report, nowMs));
        for (size_t i = 0; i < size; ++i) {
            const auto f = relay.feed(wire[i]);
            const bool arrives = (hearing != Hearing::Nothing) && !((hearing == Hearing::StopDuringTest) && (nowMs > 5000U));
            if ((f.uncheckedSize > 0U) && arrives && node.accept(f.uncheckedRaw, f.uncheckedSize, nowMs)) {
                sdv::injection::Observation seen = node.observation();
                stuck = stuck || (seen.safeState && (nowMs > 2000U));
                if (hearing == Hearing::NeverSafe) {
                    seen.safeState = false;
                } else if (hearing == Hearing::AlwaysSafeAfter) {
                    seen.safeState = seen.safeState || stuck;
                }
                if (hearing == Hearing::Standing) {
                    seen.speedMmPerS = 0U;
                }
                runner.command(seen, nowMs);
            }
        }
    }
    for (size_t i = 0; i < kRejectCount; ++i) {
        run.refused[i] = region.counters.rejected[i].load();
    }
    run.missing = region.counters.framesMissing.load();
    run.restarts = region.counters.senderRestarts.load();
    return run;
}

/* Every test of the catalogue (injection/) run by the sender's runner against the real receive checks and control logic. */
void testInjection()
{
    using sdv::injection::EventKind;
    using sdv::injection::Verdict;
    const auto at = [](Reject reason) { return static_cast<size_t>(reason); };

    const Run all = runTests(sdv::injection::selectAll());
    bool inOrder = all.events.size() == (2U * sdv::injection::kTestCount) + 1U;
    bool apart = inOrder;
    for (size_t k = 0; inOrder && (k < sdv::injection::kTestCount); ++k) {
        const sdv::injection::Event& start = all.events[2U * k];
        const sdv::injection::Event& end = all.events[(2U * k) + 1U];
        const uint16_t id = sdv::injection::kCatalogue[k].id;
        inOrder = (start.kind == EventKind::Started) && (end.kind == EventKind::Finished) && (start.test->id == id) && (end.test->id == id);
        apart = apart && ((k == 0U) || ((all.atMs[2U * k] - all.atMs[(2U * k) - 1U]) >= sdv::injection::Runner::kPrepareMs));
    }
    check(inOrder, "run -a: every test of the catalogue starts and ends, one after the other, in the order of the catalogue");
    check(apart, "run -a: each test starts at least 3 s after the one before has ended");

    /* The verdicts against the present core. A FAIL here is a finding about the core (or about a function that is not built), which these checks pin down so
     * that a change of the core or of a test shows. */
    struct Expected {
        uint16_t id;
        const char* reason;   // nullptr: passes
    };
    constexpr Expected kExpected[] = {
        {6U, nullptr}, {1U, nullptr}, {2U, nullptr}, {7U, nullptr}, {19U, nullptr}, {8U, "the old demand was used"}, {9U, "the core took old data as current"},
        {4U, nullptr}, {5U, nullptr}, {10U, nullptr}, {11U, "the steering swung back and forth"}, {12U, nullptr}, {13U, nullptr},
        {14U, "Park was commanded while the vehicle moved, after the fault was over"}, {15U, nullptr}, {16U, nullptr},
        {17U, "Park was commanded while the vehicle moved"}, {18U, "the core did not brake in time"}, {20U, "the commands stopped for longer than the limit"},
        {21U, nullptr}, {22U, "the commands stopped for longer than the limit"}, {23U, "a demand written by another program was commanded"}};
    static_assert(sizeof(kExpected) / sizeof(kExpected[0]) == sdv::injection::kTestCount, "a verdict for every test");
    for (const Expected& expected : kExpected) {
        const sdv::injection::Event* const got = all.finished(expected.id);
        const bool asExpected = (got != nullptr) && ((expected.reason == nullptr) ? (got->verdict == Verdict::Pass)
                                                                                 : ((got->verdict == Verdict::Fail) && (std::string(got->reason) == expected.reason)));
        const std::string what = "test " + std::to_string(expected.id) + ": " + ((expected.reason == nullptr) ? "passes" : ("fails, " + std::string(expected.reason))) +
                                 ((got != nullptr) && !asExpected ? std::string(" [got: ") + got->reason + "]" : std::string());
        check(asExpected, what.c_str());
    }
    check(all.done(13U, 9U, 0U), "run -a: thirteen pass and nine fail against the present core");
    check((all.finished(20U) != nullptr) && all.finished(20U)->piReported && all.finished(22U)->piReported && (all.finished(20U)->longestGapMs >= 1400U) &&
              (all.finished(21U)->longestGapMs <= 100U),
          "faults in the Pi: reported also by a core that was away; a killed core leaves a gap, a load below its priority none");
    // the counters of a run without the faults inside the Pi: a killed core starts them again from zero
    const Run onLink = runTests(sdv::injection::selectAll() & ~sdv::injection::selectGroup(sdv::injection::Group::Pi));
    check((onLink.refused[at(Reject::DecodeBadCrc)] == 91U) && (onLink.refused[at(Reject::Repeated)] == 60U) && (onLink.refused[at(Reject::BadLength)] == 30U) &&
              (onLink.refused[at(Reject::UnknownType)] == 30U) && (onLink.restarts == 1U) && (onLink.missing == 671U),
          "the faults on the link: the core refused 91 damaged, 60 repeated, 30 short and 30 unknown frames, took the replayed frames for one restart, and counted 671 missing");
    const sdv::injection::Event* one = all.finished(1U);
    const sdv::injection::Event* silent = all.finished(4U);
    check((one != nullptr) && !one->safeStateSeen && (one->framesAffected == 1U) && (silent != nullptr) && silent->safeStateSeen && (silent->safeStateAfterMs >= 400U) &&
              (silent->safeStateAfterMs <= 550U) && (silent->normalAfterMs >= 3000U) && (silent->normalAfterMs <= 3300U) && (silent->framesAffected == 90U),
          "results: one damaged frame and no reaction; a silent vehicle, the safe state within 0.55 s and normal again after about 3 s");
    std::vector<uint16_t> ids;
    for (const sdv::injection::Test& test : sdv::injection::kCatalogue) {
        ids.push_back(test.id);
    }
    check(all.codes == ids, "test code: whoever reads the region sees each test's number while it runs, in turn, and 0 between");

    const Run loss = runTests(sdv::injection::selectGroup(sdv::injection::Group::Loss));
    check(loss.done(3U, 1U, 0U) && (loss.finished(4U) != nullptr) && (loss.finished(11U) != nullptr) && (loss.finished(1U) == nullptr), "run -g loss: tests 4, 5, 10 and 11 only");
    const Run mute = runTests(sdv::injection::selectTest(4U), Hearing::NeverSafe);
    check(mute.done(0U, 1U, 0U) && !mute.finished(4U)->safeStateSeen, "a core that does not go to its safe state fails the test");
    const Run stays = runTests(sdv::injection::selectTest(4U), Hearing::AlwaysSafeAfter);
    check(stays.done(0U, 1U, 0U) && stays.finished(4U)->safeStateSeen, "a core that does not come back from its safe state fails the test");
    const Run nobody = runTests(sdv::injection::selectGroup(sdv::injection::Group::Loss), Hearing::Nothing);
    check(nobody.done(0U, 0U, 4U) && (nobody.finished(4U)->verdict == Verdict::NotRun) && (nobody.missing == 0U),
          "without the core's commands the tests are not run and nothing is injected");
    const Run stop = runTests(sdv::injection::selectTest(2U), Hearing::StopDuringTest);
    check(stop.done(0U, 1U, 0U), "commands that stop during a test fail it");
    const Run alone = runTests(sdv::injection::selectGroup(sdv::injection::Group::Pi), Hearing::NoAgent);
    check(alone.done(0U, 0U, 4U) && (std::string(alone.finished(21U)->reason) == "the Pi did not report the fault: is the fault agent running?") &&
              !alone.finished(20U)->piReported,
          "without the fault agent no fault inside the Pi passes or fails: all four are reported as not run");
    const Run standing = runTests(sdv::injection::selectTest(18U), Hearing::Standing);
    check(standing.done(0U, 0U, 1U) && (std::string(standing.finished(18U)->reason) == "the simulated vehicle was not moving"),
          "a test that needs a moving vehicle is not run on a standing one");
}

/* The runner's and the injector's own rules, and the test code in the region. The console's own checks are in injection/console_selftest.cpp. */
void testInjectionRules()
{
    sdv::injection::Runner runner;
    check(!runner.begin(0U, 0U) && runner.begin(1U, 0U) && runner.busy() && !runner.begin(2U, 10U), "runner: nothing selected, or a run going on: refused");
    sdv::injection::Injector injector;
    check(!injector.start(99U, 100U) && injector.start(4U, 1000U) && !injector.start(5U, 1500U) && (injector.activeTest(1500U) == 4U) && (injector.activeTest(4000U) == 0U) &&
              injector.start(5U, 4100U),
          "injector: an unknown test and a second one while one runs are refused; after it the next starts");

    static Region region;
    new (&region) Region();
    initialise(region);
    SafetyCore core(region);
    const bool none = activeTestCode(region, 1000U, 500U) == 0U;
    send(core, vehicleFrame(0U, 10U, 500U, 7U), 1000U);
    send(core, gatewayFrame(0U, 20U), 1010U);
    const bool seen = (activeTestCode(region, 1010U, 500U) == 7U) && (activeTestCode(region, 1501U, 500U) == 0U);
    send(core, vehicleFrame(1U, 30U, 500U, 0U), 1600U);
    check(none && seen && (activeTestCode(region, 1600U, 500U) == 0U),
          "test code: the vehicle's is in force while its frames are recent, a gateway status frame does not clear it, and a frame without a code does");
}

/* The simulated signals (esp32/common/sim_signals.hpp) through the wire and the core: what the gateway in its simulation build sends must arrive in the
 * region as it was built, and the constants of the two sides must agree. */
void testSimulatedSignals()
{
    check((sdv::sim::kUnitVehicle == kUnitVehicle) && (sdv::sim::kUnitRemote == kUnitRemote) && (sdv::sim::kTypeVehicleState == kTypeVehicleState) &&
              (sdv::sim::kTypeVehicleDrive == kTypeVehicleDrive) && (sdv::sim::kTypeRemoteDemands == kTypeRemoteDemands) &&
              (sdv::sim::kVehicleStateLength == kVehicleStateLength) && (sdv::sim::kVehicleDriveLength == kVehicleDriveLength) &&
              (sdv::sim::kRemoteDemandsLength == kRemoteDemandsLength),
          "sim: the simulator and the core agree on units, types and lengths");

    static Region region;
    initialise(region);
    SafetyCore core(region);
    uint32_t counterVehicle = 0;   // one counter per sender, for every frame it sends whatever the type (link_frame.md)
    uint32_t counterRemote = 0;
    bool allMatch = true;
    for (uint32_t nowMs = 0; nowMs < 120000U; nowMs += 250U) {
        Frame state = sdv::sim::vehicleState(nowMs);
        state.counter = counterVehicle++;
        send(core, state, nowMs);
        Frame drive = sdv::sim::vehicleDrive(nowMs);
        drive.counter = counterVehicle++;
        send(core, drive, nowMs);
        Frame demands = sdv::sim::remoteDemands(nowMs);
        demands.counter = counterRemote++;
        send(core, demands, nowMs);

        VehicleState v;
        DriveState d;
        RemoteDemands r;
        uint64_t at = 0;
        const bool read = readConsistent(region.vehicle, v, at) && readConsistent(region.drive, d, at) && readConsistent(region.remote, r, at);
        allMatch = allMatch && read && (v.speedMmPerS == sdv::link::getLe16(&state.payload[8])) && (v.cornerMm[2] == sdv::link::getLe16(&state.payload[4])) &&
                   (d.gear == drive.payload[0]) && (d.motorRpm == sdv::link::getLe16(&drive.payload[1])) && (d.batteryPct == drive.payload[3]) &&
                   (d.lights == drive.payload[5]) && (d.warnings == drive.payload[6]) && (r.throttlePct == demands.payload[0]) &&
                   (r.brakePct == demands.payload[1]) && (static_cast<uint8_t>(r.steeringPct) == demands.payload[2]) && (r.buttons == demands.payload[4]);
    }
    check(allMatch, "sim: 480 frames of each simulated type, one every 250 ms for 2 minutes, arrive in the region exactly as built");
    uint64_t refusals = 0;
    for (size_t i = 0; i < kRejectCount; ++i) {
        refusals += region.counters.rejected[i].load();
    }
    check((refusals == 0U) && (region.counters.accepted.load() == 3U * 480U) && (region.counters.framesMissing.load() == 0U),
          "sim: nothing refused, nothing missing; the three sources are counted apart");
    check(sdv::sim::vehicleDrive(8000).payload[0] == 'D' && sdv::sim::vehicleDrive(0).payload[0] == 'P' && sdv::link::getLe16(&sdv::sim::vehicleState(0).payload[8]) == 0U,
          "sim: gear sequence starts in Park with no speed (the values are consistent with each other)");
}

}  // namespace

int main()
{
    testChecker();
    testCore();
    testSimulatedSignals();
    testControl();
    testSafeStateGear();
    testSafeStateDriver();
    testCommandFrame();
    testSimVehicle();
    testRelay();
    testSimNode();
    testClosedLoop();
    testInjectionRules();
    testInjection();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
