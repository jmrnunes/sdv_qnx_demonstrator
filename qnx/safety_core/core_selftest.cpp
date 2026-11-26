/* Native test of the safety core's receive logic (qnx/safety_core/README.md). Prints PASS or FAIL for each check and exits 1 on any failure.
 * The frames are built with the link code, which the link tests check against an independent implementation, so what is tested here is the core's
 * own part: the pairing and type rules, the counter and timestamp rules, the publishing and the counters. */
#include <cstdint>
#include <iostream>
#include <new>
#include <vector>

#include "frame.hpp"
#include "control_logic.hpp"
#include "frame_checker.hpp"
#include "relay_rx.hpp"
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

/* The whole loop in one process: the simulated vehicle and remote send frames, the core receives them and decides, its commands go through the gateway's
 * assembler and are read by the simulated vehicle, whose speed follows. */
void testClosedLoop()
{
    static Region region;
    initialise(region);
    SafetyCore core(region);
    sdv::sim::SimVehicle vehicle;
    sdv::esp32::UsbFrameAssembler relay;
    uint32_t counterVehicle = 0;
    uint32_t counterRemote = 0;
    uint32_t commandCounter = 0;
    uint16_t topSpeed = 0;
    bool safeStateAfterStart = false;
    uint64_t commandsSent = 0;
    for (uint32_t nowMs = 0; nowMs < 30000U; nowMs += 50U) {
        Frame state = vehicle.state(nowMs);
        state.counter = counterVehicle++;
        send(core, state, nowMs);
        Frame demands = sdv::sim::remoteDemands(nowMs);
        demands.counter = counterRemote++;
        send(core, demands, nowMs);
        if ((nowMs % 100U) == 0U) {
            Frame drive = vehicle.drive(nowMs);
            drive.counter = counterVehicle++;
            send(core, drive, nowMs);
        }
        const Decision decision = decide(region, nowMs);   // the core's side: every 50 ms
        uint8_t wire[sdv::link::kMaxWireSize];
        const size_t size = encodeCommand(decision.command, commandCounter++, nowMs, wire, sizeof(wire));
        ++commandsSent;
        for (size_t i = 0; i < size; ++i) {   // through the gateway to the vehicle
            const auto f = relay.feed(wire[i]);
            Frame frame;
            sdv::sim::DriveCommand command;
            if ((f.uncheckedSize > 0U) && (sdv::link::decodeRaw(f.uncheckedRaw, f.uncheckedSize, frame) == sdv::link::DecodeStatus::Ok) && sdv::sim::readDriveCommand(frame, command)) {
                vehicle.command(command, nowMs);
            }
        }
        topSpeed = (vehicle.speedMmPerS() > topSpeed) ? vehicle.speedMmPerS() : topSpeed;
        if ((nowMs > 1000U) && vehicle.inOwnSafeState()) {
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
    testClosedLoop();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
