/* Native test of the safety core's receive logic (qnx/safety_core/README.md). Prints PASS or FAIL for each check and exits 1 on any failure.
 * The frames are built with the link code, which the link tests check against an independent implementation, so what is tested here is the core's
 * own part: the pairing and type rules, the counter and timestamp rules, the publishing and the counters. */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <new>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "frame.hpp"
#include "agent_logic.hpp"
#include "assist.hpp"
#include "body_controls.hpp"
#include "driving_run.hpp"
#include "inject_station.hpp"
#include "calibration_values.hpp"
#include "control_logic.hpp"
#include "cruise.hpp"
#include "fault_report.hpp"
#include "frame_checker.hpp"
#include "rear_request.hpp"
#include "hazard_request.hpp"
#include "rear_steer.hpp"
#include "injector.hpp"
#include "relay_rx.hpp"
#include "test_request.hpp"
#include "runner.hpp"
#include "sim_node.hpp"
#include "safety_core.hpp"
#include "speed_shown.hpp"
#include "sim_signals.hpp"
#include "vehicle_state.hpp"

#include "speed_capture_2026_12_11.inc"   // the stand's speed frames, for testSpeedFilter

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
    f.type = kTypeVehicle;
    f.counter = counter;
    f.timestampMs = timestampMs;
    f.length = static_cast<uint8_t>(kVehicleLength);
    f.payload[0] = kPartState;   // the state part only: the motion and the drive state are not in these checks
    uint8_t* const state = &f.payload[kVehicleStateOffset];
    for (size_t corner = 0; corner < 4; ++corner) {
        sdv::link::putLe16(&state[corner * 2U], static_cast<uint16_t>(1000U + corner));
    }
    sdv::link::putLe16(&state[8], speedMmPerS);
    state[10] = 1U;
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
    sdv::link::putLe32(&f.payload[28], 12U);
    sdv::link::putLe32(&f.payload[32], 2U);
    sdv::link::putLe32(&f.payload[36], 3U);
    sdv::link::putLe32(&f.payload[40], 31U);
    sdv::link::putLe32(&f.payload[44], 4U);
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

/* A frame that took 100 ms on its way: the host's clock reads its timestamp plus that. */
CheckResult prompt(FrameChecker& checker, const Frame& frame)
{
    return checker.check(frame, frame.timestampMs + 100U);
}

/* A restart of the sender and a replay look alike in the frame: what tells them apart is the silence before it and the sender's clock. */
void testRestartRule()
{
    FrameChecker replayed;
    replayed.check(vehicleFrame(500, 60000), 70000U);
    check(is(replayed.check(vehicleFrame(400, 55000), 70030U), Verdict::Refused, Reject::Old), "restart: a lower counter right after the last frame is a replay");
    check(is(replayed.check(vehicleFrame(417, 55500), 70000U + kRestartSilenceMs), Verdict::Refused, Reject::Old),
          "restart: also after a silence, if the sender's clock does not say it has just started");
    check(is(replayed.check(vehicleFrame(501, 60700), 70700U), Verdict::Accepted), "restart: the replay left the tracking unchanged");
    FrameChecker young;
    young.check(vehicleFrame(500, 60000), 70000U);
    check(is(young.check(vehicleFrame(1, 800), 70000U + kRestartSilenceMs - 1U), Verdict::Refused, Reject::Old), "restart: a young clock without the silence is not enough");
    check(is(young.check(vehicleFrame(1, kRestartClockMs), 70000U + kRestartSilenceMs), Verdict::AcceptedAfterRestart), "restart: a young clock after the silence is");
    FrameChecker long_;
    long_.check(vehicleFrame(500, 60000), 70000U);
    check(is(long_.check(vehicleFrame(200, 20000), 70000U + kRestartLongSilenceMs), Verdict::AcceptedAfterRestart),
          "restart: after a long silence a lower counter is taken for a restart whatever the clock reads");
}

void testLateRule()
{
    FrameChecker checker;
    checker.check(vehicleFrame(1, 1000), 5000U);   // on its way: 4000 by the difference of the two clocks
    check(is(checker.check(vehicleFrame(2, 1030), 5030U + kMaxExtraDelayMs), Verdict::Accepted), "late: a frame held back by the allowance is accepted");
    check(is(checker.check(vehicleFrame(3, 1060), 5061U + kMaxExtraDelayMs), Verdict::Refused, Reject::Late), "late: one held back longer is refused");
    check(is(checker.check(vehicleFrame(70, 3000), 9000U), Verdict::Refused, Reject::Late) && is(checker.check(vehicleFrame(71, 5100), 9100U), Verdict::AcceptedAfterGap),
          "late: frames 2 s old stay refused, and a current one is accepted again");
    FrameChecker quicker;
    quicker.check(vehicleFrame(1, 1000), 7000U);   // the first frame was itself slow
    quicker.check(vehicleFrame(2, 1030), 5030U);
    check(is(quicker.check(vehicleFrame(3, 1060), 5361U), Verdict::Refused, Reject::Late), "late: the quickest frame seen is the reference");
    FrameChecker drifting;
    bool all = true;
    for (uint32_t k = 0U; k < 3600U; ++k) {   // an hour, one frame a second, the sender's clock slow by 0.5 ms a second
        all = all && (drifting.check(vehicleFrame(k, 1000U * k), (1000U * k) + (k / 2U) + 100U).verdict != Verdict::Refused);
    }
    check(all, "late: a sender's clock that drifts by 0.5 ms a second is never taken for lateness");
}

/* A reference learnt from a sender that was hardly heard, or from before it started again, is not held for ever. */
void testReferenceRule()
{
    FrameChecker once;   // heard once, just after it started; it starts again and is heard a minute later, its counter already above the one heard
    once.check(vehicleFrame(0, 404), 10000U);
    check(is(once.check(vehicleFrame(1, 434), 70000U), Verdict::AcceptedAfterRestart) && is(once.check(vehicleFrame(2, 464), 70030U), Verdict::Accepted),
          "reference: a sender heard once and started again is taken back");
    FrameChecker away;   // a longer session, then out of reach while it starts again, heard when its counter has passed the old one
    away.check(vehicleFrame(100, 3300), 10000U);
    check(is(away.check(vehicleFrame(2000, 30000), 70000U), Verdict::AcceptedAfterRestart), "reference: a sender that started during a long silence is taken back");
    FrameChecker stalled;   // heard once, then every frame 0.8 s longer on the way: no restart, but the one reference was not a fair one
    stalled.check(vehicleFrame(0, 400), 10000U);
    bool refusedFirst = true;
    for (uint32_t k = 1U; (400U + (30U * k) + 800U) < (kYoungReferenceMs - 100U); ++k) {
        refusedFirst = refusedFirst && is(stalled.check(vehicleFrame(k, 400U + (30U * k)), 10000U + (30U * k) + 800U), Verdict::Refused, Reject::Late);
    }
    const uint32_t k = 400U;
    check(refusedFirst && is(stalled.check(vehicleFrame(k, 400U + (30U * k)), 10000U + (30U * k) + 800U), Verdict::AcceptedAfterRestart),
          "reference: one taken at a sender's start expires after ten seconds with nothing accepted");
    FrameChecker running;   // a sender that has run for a minute: held back, its frames stay refused however long
    running.check(vehicleFrame(500, 60000), 70000U);
    check(is(running.check(vehicleFrame(501, 60030), 90000U), Verdict::Refused, Reject::Late) && is(running.check(vehicleFrame(900, 72000), 110000U), Verdict::Refused, Reject::Late),
          "reference: a running sender's held back frames stay refused, also after long silences");
}

void testChecker()
{
    FrameChecker checker;
    check(is(prompt(checker, vehicleFrame(10, 1000)), Verdict::Accepted), "checker: the first frame of a unit is accepted");
    check(is(prompt(checker, vehicleFrame(11, 1010)), Verdict::Accepted), "checker: counter + 1 is accepted");
    CheckResult gap = prompt(checker, vehicleFrame(15, 1050));
    check(is(gap, Verdict::AcceptedAfterGap) && (gap.framesMissing == 3U), "checker: a gap is accepted and says how many frames are missing (3)");
    check(is(prompt(checker, vehicleFrame(15, 1050)), Verdict::Refused, Reject::Repeated), "checker: the same counter again is refused as repeated");
    check(is(prompt(checker, vehicleFrame(14, 1060)), Verdict::Refused, Reject::Old), "checker: a lower counter with a later timestamp is refused as old");
    check(is(prompt(checker, vehicleFrame(16, 1000)), Verdict::Refused, Reject::TimestampBackwards), "checker: a higher counter with an earlier timestamp is refused");
    check(is(prompt(checker, vehicleFrame(16, 1060)), Verdict::Accepted), "checker: a refused frame left the tracking unchanged (16 follows 15)");
    check(is(checker.check(vehicleFrame(1, 40), 6000U), Verdict::AcceptedAfterRestart),
          "checker: counter and timestamp lower, a young clock after a silence: a restart of the sender");
    check(is(prompt(checker, vehicleFrame(2, 50)), Verdict::Accepted), "checker: after a restart the tracking starts again from the new frame");

    FrameChecker other;
    Frame wrongUnit = vehicleFrame(1, 10);
    wrongUnit.unit = 5;
    check(is(prompt(other, wrongUnit), Verdict::Refused, Reject::UnknownUnit), "checker: a unit that is not paired is refused");
    Frame testChannel = vehicleFrame(1, 10);
    testChannel.channel = sdv::link::Channel::Test;
    check(is(prompt(other, testChannel), Verdict::Refused, Reject::TestChannel), "checker: a test channel frame is refused");
    Frame wrongType = vehicleFrame(1, 10);
    wrongType.type = 99;
    check(is(prompt(other, wrongType), Verdict::Refused, Reject::UnknownType), "checker: a type the unit does not send is refused");
    Frame vehicleSendingGatewayType = vehicleFrame(1, 10);
    vehicleSendingGatewayType.type = kTypeGatewayStatus;
    check(is(prompt(other, vehicleSendingGatewayType), Verdict::Refused, Reject::UnknownType), "checker: the vehicle sending the gateway's type is refused");
    Frame wrongLength = vehicleFrame(1, 10);
    wrongLength.length = 10;
    check(is(prompt(other, wrongLength), Verdict::Refused, Reject::BadLength), "checker: a payload of the wrong length is refused");
    check(is(prompt(other, vehicleFrame(1, 10)), Verdict::Accepted), "checker: none of those refusals started the tracking of the unit");

    FrameChecker units;
    prompt(units, vehicleFrame(100, 5000));
    check(is(prompt(units, gatewayFrame(1, 100)), Verdict::Accepted), "checker: the gateway's counters are tracked apart from the vehicle's");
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
    check(readConsistent(region.lastFrame, last, at) && (last.unit == kUnitVehicle) && (last.type == kTypeVehicle) && (last.counter == 1U) && (last.timestampMs == 100U) && (last.testTag == 77U),
          "core: the last accepted frame is published with its unit, type, counter, sender time and test tag (what the auditor joins to an injection record)");
    check(readConsistent(region.vehicle, state, at) && (state.counter == 1U) && (state.speedMmPerS == 1234U) && (state.cornerMm[3] == 1003U) && (state.flags == 1U) &&
              (at == 5000U),
          "core: an accepted vehicle frame is published with its values and the host time");
    send(core, gatewayFrame(1, 100), 5100U);
    GatewayStatus gateway;
    check(readConsistent(region.gateway, gateway, at) && (gateway.queued == 7U) && (gateway.droppedQueueFull == 8U) && (gateway.droppedUsbFull == 9U) && (gateway.framesFromPi == 100U) &&
              (gateway.framesToRadio == 99U) && (gateway.droppedFromPi == 1U) && (gateway.msSinceFromPi == 42U) && (gateway.failsafeSent == 12U) && (gateway.failsafeRefused == 2U) && (gateway.piMissing == 3U) &&
              (gateway.piLongestGapMs == 31U) && (gateway.piLongGaps == 4U) && (at == 5100U),
          "core: the gateway's status frame (48 bytes: the Pi-to-radio counters, the failsafe's, what it saw of the Pi) goes to its own slot");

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

    send(core, vehicleFrame(1, 20), 8000U);   // the sender was silent and its clock is young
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

/* One decision by a core that remembers nothing yet. */
Decision decideFresh(const Region& region, uint64_t nowMs)
{
    DecisionMemory memory;
    return decide(region, nowMs, memory);
}

/* A decision about states renewed at `atMs`: the vehicle's two, and the remote's only if `remote`, with this brake and steering. */
Decision decideAt(Region& region, DecisionMemory& memory, uint64_t atMs, bool remote, uint8_t brake = 0U, int8_t steering = 40)
{
    publish(region.vehicle, VehicleState{}, atMs);
    DriveState drive;
    drive.gear = 'D';
    publish(region.drive, drive, atMs);
    if (remote) {
        RemoteDemands demands;
        demands.throttlePct = 50;
        demands.brakePct = brake;
        demands.steeringPct = steering;
        demands.gearRequest = 'D';
        publish(region.remote, demands, atMs);
    }
    return decide(region, atMs, memory);
}

/* The steering trim: added to the driver's steering, at most kTrimAuthorityPct of the range, never beyond the range; and it travels in the demands frame. */
void testTrim()
{
    const auto decideTrim = [](int8_t steering, int8_t trim, bool safeState) {
        Region& region = fixture(10000, 0, 0, steering, 'D', 0, 0, 'D');
        RemoteDemands r;
        r.steeringPct = steering;
        r.trimPct = trim;
        r.gearRequest = 'D';
        publish(region.remote, r, 10000);
        return decideFresh(region, safeState ? 10300 : 10100).command.steeringPct;
    };
    check(decideTrim(0, 0, false) == 0, "trim: none, no change");
    check((decideTrim(0, 100, false) == kTrimAuthorityPct) && (decideTrim(0, -100, false) == -kTrimAuthorityPct), "trim: its whole travel moves the centre by the limit only");
    check(decideTrim(0, 50, false) == (kTrimAuthorityPct / 2), "trim: half the travel, half the limit");
    check((decideTrim(30, 100, false) == (30 + kTrimAuthorityPct)) && (decideTrim(-30, 100, false) == (-30 + kTrimAuthorityPct)), "trim: added to the steering whichever side");
    check((decideTrim(95, 100, false) == 100) && (decideTrim(-95, -100, false) == -100), "trim: the sum stays inside the steering range");
    check((decideTrim(0, 127, false) == kTrimAuthorityPct) && (decideTrim(0, -128, false) == -kTrimAuthorityPct), "trim: a value beyond its travel is limited to it");

    Frame demands = sdv::sim::remoteDemands(5000U);
    demands.payload[5] = static_cast<uint8_t>(static_cast<int8_t>(-60));
    Region received;
    new (&received) Region();
    initialise(received);
    SafetyCore core(received);
    send(core, demands, 1000U);
    RemoteDemands r;
    uint64_t at = 0;
    check((demands.length == 6U) && readConsistent(received.remote, r, at) && (r.trimPct == -60), "trim: the demands frame carries it (six bytes) and the core publishes it");
    demands.length = 5U;
    send(core, demands, 1100U);
    check(readConsistent(received.remote, r, at) && (at == 1000U), "trim: a demands frame of the old length is refused");
}

/* A lost source is taken back only after it has been good without a break. */
void testSourceReturn()
{
    static Region region;
    new (&region) Region();
    initialise(region);
    DecisionMemory memory;
    check(decideAt(region, memory, 10000U, true).mode == CommandMode::Normal, "return: a source never seen lost is trusted at once");
    check(decideAt(region, memory, 10000U + kStaleAfterMs + 30U, false).mode == CommandMode::RemoteStale, "return: the remote goes stale");
    const uint64_t backMs = 11000U;
    Decision d = decideAt(region, memory, backMs, true);
    check((d.mode == CommandMode::RemoteStale) && (d.command.throttlePct == 0U) && (d.command.steeringPct == 0) && (d.command.brakePct == kSafeStateBrakePct),
          "return: heard again, the remote is not yet trusted: safe state, steering centred");
    d = decideAt(region, memory, backMs + 30U, true, 90U);
    check((d.mode == CommandMode::RemoteStale) && (d.command.brakePct == 90U) && (d.command.steeringPct == 0), "return: but a larger brake of the driver is taken at once");
    bool held = true;
    for (uint64_t atMs = backMs + 60U; atMs < backMs + kReturnAfterMs; atMs += 30U) {
        held = held && (decideAt(region, memory, atMs, true).mode == CommandMode::RemoteStale);
    }
    d = decideAt(region, memory, backMs + kReturnAfterMs, true);
    check(held && (d.mode == CommandMode::Normal) && (d.command.steeringPct == 40), "return: good without a break for the return time, it is trusted again");

    decideAt(region, memory, 20000U, false);   // lost again
    for (uint64_t atMs = 20100U; atMs <= 20700U; atMs += 30U) {
        decideAt(region, memory, atMs, true);
    }
    decideAt(region, memory, 20700U + kReturnGapMs + 20U, false);   // a break shorter than the stale limit
    bool still = true;
    for (uint64_t atMs = 20950U; atMs < 20950U + kReturnAfterMs; atMs += 30U) {
        still = still && (decideAt(region, memory, atMs, true).mode == CommandMode::RemoteStale);
    }
    check(still && (decideAt(region, memory, 20950U + kReturnAfterMs, true).mode == CommandMode::Normal),
          "return: a break longer than the allowed gap starts the count again, although the source never became stale in it");
}

/* The gear while all is well: the lever's, taken over at a standstill and held while the vehicle moves, whatever the vehicle's report says. */
void testGearGuard()
{
    GearGuard gear;
    check((gear.select('D', 'P', true) == 'D') && (gear.select('D', 'P', false) == 'D'),
          "gear guard: the lever's gear taken over at a standstill is held when the vehicle pulls away, though its report still says Park");
    check((gear.select('R', 'D', false) == 'D') && (gear.select('R', 'D', true) == 'R'), "gear guard: a lever moved while driving applies once the vehicle stands");
    check((gear.select('X', 'N', true) == 'R') && (gear.select('X', 'N', false) == 'R'), "gear guard: a lever that gives no gear changes nothing");
    GearGuard restarted;
    check((restarted.select('R', 'D', false) == 'D') && (restarted.select('R', 'P', false) == 'D'),
          "gear guard: restarted while moving it takes the vehicle's report once, not the lever, and holds it");
    GearGuard nothing;
    check((nothing.select('X', 'X', false) == kGearKeep) && (nothing.select('X', 'X', true) == kGearKeep), "gear guard: with no gear from either, none is commanded");
}

void testControl()
{
    Decision d = decideFresh(fixture(10000, 90, 0, 10, 'D', 0, 0, 'P'), 10100);
    check((d.mode == CommandMode::Normal) && (d.command.throttlePct == kMaxThrottlePct) && (d.command.brakePct == 0U) && (d.command.steeringPct == 10) && (d.command.gear == 'D') &&
              (d.command.flags == 0U),
          "control: current demands pass; the throttle is limited to its maximum; a gear change is allowed at a standstill");
    d = decideFresh(fixture(10000, 50, 20, 0, 'D', 0, 0, 'D'), 10100);
    check((d.command.throttlePct == 0U) && (d.command.brakePct == 20U), "control: a brake demand takes the throttle away");
    d = decideFresh(fixture(10000, 40, 0, 0, 'R', 0, 500, 'D'), 10100);
    check(d.command.gear == 'D', "control: a gear change is not passed on while the vehicle moves");
    d = decideFresh(fixture(10000, 0, 0, 127, 'D', 0, 0, 'D'), 10100);
    const Decision left = decideFresh(fixture(10000, 0, 0, -128, 'D', 0, 0, 'D'), 10100);
    check((d.command.steeringPct == 100) && (left.command.steeringPct == -100), "control: steering is limited to -100 .. +100");
    d = decideFresh(fixture(10000, 0, 0, 0, 'X', 0, 0, 'N'), 10100);
    check(d.command.gear == 'N', "control: a gear request that is not a gear is ignored");
    d = decideFresh(fixture(10000, 0, 0, 0, 'D', 0x01, 0, 'D'), 10100);
    check((d.command.flags & kFlagHazard) != 0U && (d.command.flags & kFlagSafeState) == 0U, "control: the hazard button is passed on, and is not the safe state");

    Region& stale = fixture(10000, 60, 0, 0, 'D', 0, 0, 'D');
    VehicleState v;
    v.speedMmPerS = 0;
    publish(stale.vehicle, v, 10550);
    DriveState dr;
    dr.gear = 'D';
    publish(stale.drive, dr, 10550);
    d = decideFresh(stale, 10600);   // the remote is 600 ms old
    check((d.mode == CommandMode::RemoteStale) && (d.command.throttlePct == 0U) && (d.command.brakePct == kSafeStateBrakePct) &&
              ((d.command.flags & (kFlagHazard | kFlagSafeState)) == (kFlagHazard | kFlagSafeState)) && (d.command.gear == 'D'),
          "control: a remote older than the stale time (470 ms) puts the command in the safe state (no throttle, brake, hazard lights), gear unchanged");
    d = decideFresh(fixture(10000, 60, 0, 0, 'D', 0, 0, 'D'), 10600);
    check(d.mode == CommandMode::VehicleStale && d.command.throttlePct == 0U && d.command.brakePct == kSafeStateBrakePct && d.command.gear == kGearKeep,
          "control: a vehicle state older than the stale time gives the same safe state; its old speed does not count as a standstill");
    Region empty;
    initialise(empty);
    d = decideFresh(empty, 10000);
    check(d.mode == CommandMode::VehicleStale && d.command.brakePct == kSafeStateBrakePct && d.command.gear == kGearKeep,
          "control: nothing received yet is the safe state, and no gear is commanded");
    d = decideFresh(fixture(10000, 60, 0, 0, 'D', 0, 0, 'D'), 9000);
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
    return decideFresh(region, 10600).command.gear;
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
    const Decision d = decideFresh(region, 10600);   // the speed and the remote are 600 ms old, the drive state is current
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
    return decideFresh(region, 10600);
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
              sdv::sim::readDriveCommand(frame, read) && (read.throttlePct == 55U) && (read.steeringPct == -37) && (read.gear == 'D') && (read.flags == kFlagHazard) && (read.errorCode == sdv::sim::kErrorNone),
          "command: the drive command frame decodes (unit 3, type 4) and the simulated vehicle reads the same values");
    check((kUnitCore == sdv::sim::kUnitCore) && (kTypeDriveCommand == sdv::sim::kTypeDriveCommand) && (kDriveCommandLength == sdv::sim::kDriveCommandLength) && (kFlagHazard == sdv::sim::kFlagHazard) &&
              (kFlagSafeState == sdv::sim::kFlagSafeState),
          "command: the core and the simulator agree on the unit, type, length and flags");
}

/* When commands go out: at once on a new motion reading, never closer than the minimum gap, and on the timer without one. */
void testCommandTiming()
{
    CommandTiming timer(1000U);
    check(!timer.due(1029U, 0U) && timer.due(1030U, 0U) && !timer.due(1059U, 0U) && timer.due(1060U, 0U), "timing: with no motion data a command every 30 ms");
    check(timer.due(1073U, 2U) && !timer.due(1074U, 2U), "timing: a new motion reading is answered at once, and once");
    check(!timer.due(1078U, 4U) && !timer.due(1082U, 4U) && timer.due(1083U, 4U), "timing: a reading that follows closely waits for the 10 ms gap");
    check(!timer.due(1090U, 5U), "timing: a slot being written is no reading");
    check(!timer.due(1113U, 4U) && !timer.due(1127U, 4U) && timer.due(1128U, 4U), "timing: while readings flow, the timer waits 45 ms for the next one");
    check(timer.due(1173U, 4U) && !timer.due(1202U, 4U) && timer.due(1203U, 4U), "timing: when they stop, it returns to every 30 ms");
    check((timer.waitMs(1203U) == 30U) && (timer.waitMs(1240U) == 0U), "timing: it says how long until the timer sends");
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
    check((vehicle.gear() == 'D') && (vehicle.speedMmPerS() == 9000U) && !vehicle.inOwnSafeState(), "vehicle model: 50 % throttle gives 9 m/s (full-size) after a second or two; the gear changed at standstill");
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
    check(vehicle.speedMmPerS() == 0U, "vehicle model: 50 % brake stops it within 1.5 s (12 m/s squared)");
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
    check((before == 9000U) && vehicle.inOwnSafeState() && (vehicle.speedMmPerS() < before) && ((silent.payload[5] & sdv::sim::kLightHazard) != 0U),
          "vehicle model: commands that stop arriving put it in its own safe state: it brakes by itself and shows its hazard lights");
}

/* The attitude the model reports: the body leans out of a left turn and the nose dips under braking, within the springs' travel. */
void testSimBody()
{
    sdv::sim::SimVehicle vehicle;
    sdv::sim::DriveCommand drive;
    drive.throttlePct = 50;
    drive.gear = 'D';
    drive.steeringPct = -40;   // to the left
    sdv::sim::Motion motion;
    uint32_t t = 1000;
    for (; t < 4000; t += 20) {
        vehicle.command(drive, t);
        motion = vehicle.motion(t);
    }
    check((motion.ayMps2 > 1.0F) && (motion.rollRad > 0.01F) && (motion.rollRad < 0.22F) && (std::fabs(motion.pitchRad) < 0.01F),
          "vehicle model: in a left turn at a steady speed the body leans right side down and does not pitch");
    drive.throttlePct = 0;
    drive.brakePct = 50;
    float lowest = 0.0F;
    for (const uint32_t end = t + 700; t < end; t += 20) {
        vehicle.command(drive, t);
        lowest = std::min(lowest, vehicle.motion(t).pitchRad);
    }
    check((lowest < -0.02F) && (lowest > -0.22F), "vehicle model: braking dips the nose");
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
    size_t perType[6] = {};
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
    check(onlyOnPeriod && (perType[kTypeVehicle] == 33U) && (perType[kTypeRemoteDemands] == 33U),
          "sim node: polled every millisecond for 1 s it sends 33 vehicle frames and 33 remote demands, only when a period ends");
    check(countersInOrder, "sim node: one counter for the vehicle and one for the remote, in order, each frame stamped with the time it was made");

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
    Assist assist;
    DecisionMemory memory;
    sdv::esp32::UsbFrameAssembler relay;
    uint32_t commandCounter = 0;
    uint16_t topSpeed = 0;
    bool safeStateAfterStart = false;
    uint64_t commandsSent = 0;
    for (uint32_t nowMs = 30U; nowMs <= 30000U; nowMs += 30U) {
        const sdv::sim::SimNode::Due due = node.poll(nowMs);
        for (size_t i = 0; i < due.packetCount; ++i) {
            sendPacket(core, due.packets[i], nowMs);
        }
        Decision decision = decide(region, nowMs, memory);   // the core's side: once a command period
        assist.apply(region, nowMs, 0, decision.command);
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
    check(!safeStateAfterStart && (commandsSent == 1000U), "closed loop: after the first second the vehicle is never in its own safe state: the commands arrive in time");
    check(topSpeed > 300U, "closed loop: once the remote asks for Drive and throttle, the vehicle's speed follows the commands the core sent back");
}

/* One sample for the stability control: driving at `speed`, the front wheels at `front`, the vehicle following them except for `extraYaw`. */
StabilityInput driving(uint32_t sample, float speedMps, float frontRad, float extraYaw, bool reversing = false)
{
    const float yaw = speedMps * std::tan(frontRad) / sdv::calibration::kVehicleWheelbaseM;
    StabilityInput in;
    in.nowMs = 1000U + (50U * sample);
    in.speedValid = true;
    in.speedMps = speedMps;
    in.speedAtMs = in.nowMs;
    in.speedCounter = sample;
    in.speedTimeMs = static_cast<uint32_t>(in.nowMs);
    in.reversing = reversing;
    in.motionValid = true;
    in.ayMps2 = (speedMps * yaw) + (((sample % 2U) == 0U) ? 0.01F : -0.01F);   // never quite the same twice
    in.yawRateRadps = yaw + extraYaw;
    in.motionAtMs = in.nowMs;
    in.motionCounter = sample;
    in.motionTimeMs = static_cast<uint32_t>(in.nowMs);
    in.frontAngleRad = frontRad;
    return in;
}

/* What the whole-loop tests do not reach: the calibration's use, reversing, the grip limit and the limits of emergency braking. */
void testSafetyFunctions()
{
    namespace cal = sdv::calibration;
    check((std::fabs(cal::kVehicleWheelbaseM - 4.2F) < 0.001F) && (std::fabs(cal::kVehicleTrackWidthM - 2.76F) < 0.001F), "calibration: the model's 35 cm and 23 cm at a scale of 12");
    Stability reversing;
    StabilityOutput out;
    for (uint32_t k = 0U; k < 40U; ++k) {
        out = reversing.step(driving(k, 14.0F, 0.2F, 0.8F, true));
    }
    check((out.state == StabilityState::LowSpeed) && (out.rearAngleDeciDeg == 0) && (out.brakePct == 0U), "stability: reversing, it does not act");
    Stability limited;
    bool within = true;
    for (uint32_t k = 0U; k < 60U; ++k) {
        out = limited.step(driving(k, 14.0F, 0.0F, 3.0F));
        within = within && (std::fabs(static_cast<float>(out.rearAngleDeciDeg)) <= ((10.0F * cal::kSteeringRearMaxDeg) + 0.5F));
    }
    check(within && (out.state == StabilityState::Oversteer) && (out.rearAngleDeciDeg > 0), "stability: against a large yaw to the left the rear goes left, never beyond its limit");
    Stability grip;
    for (uint32_t k = 0U; k < 40U; ++k) {   // the wheels ask for far more than the tyres give: the vehicle yaws at the grip limit, runs wide, and must not be steered into more
        StabilityInput in = driving(k, 30.0F, 0.4F, 0.0F);
        in.yawRateRadps = cal::kStabilityGripLatMaxMps2 / 30.0F;
        in.ayMps2 = cal::kStabilityGripLatMaxMps2 + (((k % 2U) == 0U) ? 0.01F : -0.01F);
        out = grip.step(in);
    }
    check((out.state == StabilityState::Understeer) && (out.brakePct > 0U) && (out.rearAngleDeciDeg == 0), "stability: beyond the grip limit it brakes and keeps the rear straight");

    const float minSpeed = cal::kStabilityMinSpeedMps;
    check(std::fabs((minSpeed * 3.6F) - 35.0F) < 0.01F, "stability: it acts from 35 km/h");
    Stability slower;
    Stability faster;
    StabilityOutput below;
    for (uint32_t k = 0U; k < 40U; ++k) {
        below = slower.step(driving(k, minSpeed - 0.2F, 0.0F, 3.0F));
        out = faster.step(driving(k, minSpeed + 0.2F, 0.0F, 3.0F));
    }
    check((below.state == StabilityState::LowSpeed) && (out.state == StabilityState::Oversteer), "stability: a large yaw just below that speed is left alone, just above it is corrected");

    // the rear-steering mode: its angle is sent while the control does not correct, overridden while it does, and sent again once the correction has ended
    Stability overriding;
    StabilityInput asked = driving(0U, 14.0F, 0.0F, 0.0F);
    asked.requestedRearDeciDeg = -100;
    const bool passes = overriding.step(asked).rearAngleDeciDeg == -100;
    for (uint32_t k = 1U; k < 30U; ++k) {
        asked = driving(k, 14.0F, 0.0F, 3.0F);
        asked.requestedRearDeciDeg = -100;
        out = overriding.step(asked);
    }
    check(passes && (out.state == StabilityState::Oversteer) && (out.rearAngleDeciDeg > 0), "stability: it overrides the requested rear angle while it corrects");
    for (uint32_t k = 30U; k < 100U; ++k) {   // the disturbance is gone; the vehicle now yaws as the rear angle sent steers it
        const float rear = out.rearAngleRad;
        asked = driving(k, 14.0F, 0.0F, -14.0F * std::tan(rear) / cal::kVehicleWheelbaseM);
        asked.ayMps2 = (14.0F * asked.yawRateRadps) + (((k % 2U) == 0U) ? 0.01F : -0.01F);
        asked.requestedRearDeciDeg = -100;
        out = overriding.step(asked);
    }
    check((out.state == StabilityState::Normal) && (out.rearAngleDeciDeg == -100), "stability: after the correction, back at the centre, the requested angle is sent again");

    // at 35.5 km/h the mode still steers the rear against the front (fade 0.3); the vehicle yaws as both axles steer it, which is not oversteer
    const auto steered = [](uint32_t k, int16_t rearDeciDeg, bool told) {
        const float speed = 35.5F / 3.6F;
        const float share = std::min(1.0F, static_cast<float>(k) / 20.0F);   // the wheels turn in over a second
        const float front = 0.35F * share;
        const float rearAsked = static_cast<float>(rearDeciDeg) * share;
        const float rear = rearAsked * (3.14159265F / 1800.0F);
        StabilityInput in = driving(k, speed, front, 0.0F);
        in.yawRateRadps = speed * (std::tan(front) - std::tan(rear)) / sdv::calibration::kVehicleWheelbaseM;
        in.ayMps2 = (speed * in.yawRateRadps) + (((k % 2U) == 0U) ? 0.01F : -0.01F);
        in.requestedRearDeciDeg = told ? static_cast<int16_t>(std::lround(rearAsked)) : static_cast<int16_t>(0);
        return in;
    };
    Stability told;
    Stability notTold;
    bool calm = true;
    bool fooled = false;
    for (uint32_t k = 0U; k < 60U; ++k) {
        const StabilityOutput t = told.step(steered(k, -60, true));
        calm = calm && (t.state == StabilityState::Normal) && (t.brakePct == 0U);
        fooled = fooled || (notTold.step(steered(k, -60, false)).state == StabilityState::Oversteer);
    }
    check(calm && fooled, "stability: the mode's rear steering at 35.5 km/h is not taken for oversteer, which it would be if the control were not told of it");

    check(stoppingDistanceM(0.0F) == cal::kAebMarginM && (stoppingDistanceM(20.0F) > (2.0F * stoppingDistanceM(10.0F) - cal::kAebMarginM)),
          "emergency braking: the distance needed grows faster than the speed");
    const auto sample = [](uint32_t k, uint8_t gear, float speedMps, float distanceM, uint8_t throttle) {
        BrakeInput in;
        in.nowMs = 1000U + (50U * k);
        in.dataValid = true;
        in.counter = k;
        in.speedMps = speedMps;
        in.cornerM = {distanceM, distanceM, 60.0F, 60.0F};
        in.gear = gear;
        in.throttleKnown = true;
        in.throttlePct = throttle;
        return in;
    };
    EmergencyBrake approach;
    {
        const float stop = stoppingDistanceM(10.0F);
        const float from = easeFromM(10.0F);
        check((std::fabs(from - (cal::kAebEaseFactor * stop)) < 0.001F) && (easeShare(10.0F, from + 0.1F) == 0.0F) &&
              (std::fabs(easeShare(10.0F, 0.5F * (from + stop)) - 0.5F) < 0.01F) && (easeShare(10.0F, stop) == 1.0F) && (brakeShare(10.0F, stop) == 0.0F),
              "emergency braking: the throttle is eased in proportion from twice the stopping distance, none left at the stopping distance, where the brake starts");
        check((std::fabs(brakeShare(10.0F, 0.5F * (stop + cal::kAebMarginM)) - 0.5F) < 0.01F) && (brakeShare(10.0F, cal::kAebMarginM) == 1.0F) &&
              (brakeShare(10.0F, 0.5F) == 1.0F), "emergency braking: the brake rises in proportion from the stopping distance, full at the margin and within it");
    }
    bool warnedBefore = true;
    for (float speed = 1.0F; speed <= 60.0F; speed += 0.5F) {   // an obstacle that stands still, approached at a constant speed, at 50 ms a sample
        EmergencyBrake closing;
        float distance = easeFromM(speed) + (speed * 1.0F);
        uint32_t k = 0U;
        bool warnedEarlier = false;
        BrakeOutput seen;
        while (!seen.braking && (distance > 0.0F)) {
            seen = closing.step(sample(k, 'D', speed, distance, 50U));
            warnedEarlier = warnedEarlier || seen.warning;
            ++k;
            distance -= speed * 0.05F;
        }
        warnedBefore = warnedBefore && seen.braking && !seen.warning && warnedEarlier;
    }
    check(warnedBefore, "emergency braking: from 1 to 60 m/s towards a standing obstacle the driver is warned before the brake, and the warning ends when it starts");
    const float betweenM = 0.5F * (easeFromM(10.0F) + stoppingDistanceM(10.0F));   // in the middle of the easing
    bool warned = false;
    bool warnedFirst = true;
    for (uint32_t k = 0U; k < 4U; ++k) {
        const BrakeOutput near = approach.step(sample(k, 'D', 10.0F, betweenM, 50U));
        warned = near.warning;
        warnedFirst = warnedFirst && !near.braking && ((k > 0U) || !near.warning);
    }
    check(warned && warnedFirst, "emergency braking: eased and warned after two samples in the easing distance, without braking");
    bool lingers = false;
    const uint32_t halfClear = 4U + static_cast<uint32_t>(cal::kAebClearS * 10.0F);   // half the release time after the path cleared (samples 50 ms apart)
    for (uint32_t k = 4U; k < 40U; ++k) {
        const BrakeOutput near = approach.step(sample(k, 'D', 10.0F, 60.0F, 50U));
        lingers = (k == halfClear) ? near.warning : lingers;
        warned = near.warning;
    }
    check(lingers && !warned, "emergency braking: the warning ends only when the path has been clear for the release time");
    BrakeInput dim = sample(60U, 'D', 10.0F, betweenM, 50U);
    static_cast<void>(approach.step(dim));
    dim = sample(61U, 'D', 10.0F, betweenM, 50U);
    const bool again = approach.step(dim).warning;
    dim.dataValid = false;
    const BrakeOutput unseen = approach.step(dim);
    check(again && !unseen.warning && unseen.unavailable, "emergency braking: no warning while it cannot see the path");
    EmergencyBrake neutral;
    EmergencyBrake standing;
    EmergencyBrake once;
    bool quiet = true;
    for (uint32_t k = 0U; k < 10U; ++k) {
        quiet = quiet && !neutral.step(sample(k, 'N', 10.0F, 1.0F, 50U)).braking && !standing.step(sample(k, 'D', 0.0F, 1.0F, 50U)).braking &&
                !once.step(sample(k, 'D', 10.0F, (k == 4U) ? 1.0F : 60.0F, 50U)).braking;
    }
    check(quiet, "emergency braking: not in Neutral, not at a standstill, and not for a single close reading");
    EmergencyBrake held;
    bool stays = false;
    for (uint32_t k = 0U; k < 40U; ++k) {
        stays = held.step(sample(k, 'D', 10.0F, 1.0F, 100U)).braking;
    }
    check(stays, "emergency braking: a throttle that is simply held down does not override it");
    // held at 50 % when the braking begins; each reading is 50 ms after the one before
    struct Pedal {
        EmergencyBrake brake{};
        uint32_t k = 0U;
        bool at(uint8_t throttle, uint32_t readings = 4U)
        {
            bool braking = true;
            for (uint32_t n = 0U; n < readings; ++n) {
                BrakeInput in;
                in.nowMs = 1000U + (50U * k);
                in.dataValid = true;
                in.counter = k++;
                in.speedMps = 10.0F;
                in.cornerM = {1.0F, 1.0F, 60.0F, 60.0F};
                in.gear = 'D';
                in.throttleKnown = true;
                in.throttlePct = throttle;
                braking = brake.step(in).braking;
            }
            return braking;
        }
    };
    check((pumpTopPct(50U) == 60U) && (pumpTopPct(60U) == 73U) && (pumpTopPct(80U) == 95U) && (pumpTopPct(20U) == 26U) && (pumpTopPct(9U) == 0U) && (pumpTopPct(91U) == 0U),
          "override: the top of a pump is 1.3 times the held throttle less 5 points, full throttle at most, always clear of the margin; none below 10 % or above 90 %");
    Pedal twice;
    const bool before = twice.at(50U) && twice.at(65U) && twice.at(50U) && twice.at(65U);
    check(before && !twice.at(50U, 1U), "override: 50, 65, 50, 65, 50 % deactivates the braking, at the second return");
    BrakeInput silenced = sample(twice.k, 'D', 10.0F, 1.0F, 50U);
    silenced.nowMs = 1000U + (50U * twice.k);
    ++twice.k;
    check(!twice.brake.step(silenced).warning, "override: it silences the warning as well");
    bool off = true;
    off = !twice.at(50U, static_cast<uint32_t>((cal::kAebOverrideS * 20.0F) - 3.0F)) && off;
    check(off && twice.at(50U, 8U), "override: it stays off for the override time and comes back by itself");
    Pedal rough;
    check(rough.at(50U) && rough.at(61U) && rough.at(45U) && rough.at(72U) && !rough.at(55U), "override: an imprecise trigger counts within 5 points, and a pump may go higher");
    Pedal small;
    check(small.at(50U) && small.at(59U) && small.at(50U) && small.at(59U) && small.at(50U), "override: pumps that stay short of the top do nothing");
    Pedal single;
    check(single.at(50U) && single.at(65U) && single.at(50U, 100U), "override: one pump does nothing");
    Pedal slow;
    check(slow.at(50U) && slow.at(65U) && slow.at(50U, 70U) && slow.at(65U) && slow.at(50U), "override: a second pump after more than 3 s does not complete the first");
    check(!(slow.at(65U) && slow.at(50U)), "override: two pumps in time after that do");
    Pedal letGo;
    check(letGo.at(50U) && letGo.at(65U) && letGo.at(50U) && letGo.at(0U) && letGo.at(65U) && letGo.at(50U), "override: letting go cancels the sequence");
    Pedal elsewhere;
    check(elsewhere.at(50U) && elsewhere.at(65U) && elsewhere.at(30U) && elsewhere.at(65U) && elsewhere.at(30U), "override: coming back elsewhere than the held throttle does not count");
    Pedal steady;
    bool kept = steady.at(20U);
    for (uint32_t n = 0U; n < 10U; ++n) {
        kept = steady.at(25U, 1U) && steady.at(15U, 1U) && kept;
    }
    check(kept, "override: a trigger that wavers by the margin never counts");
    BrakeInput lost = sample(40U, 'D', 10.0F, 1.0F, 100U);
    lost.dataValid = false;
    const BrakeOutput blind = held.step(lost);
    check(blind.braking && blind.unavailable, "emergency braking: distances lost during a braking: it goes on, and says it cannot see");
}

/* Emergency braking's staged response (2026-12-13): the throttle eased, then the brake, in proportion to the distance at the present speed. Samples 50 ms apart. */
void testEmergencyCurves()
{
    struct Drive {
        EmergencyBrake brake{};
        uint32_t k = 0U;
        BrakeOutput step(float speedMps, float distanceM)
        {
            BrakeInput in;
            in.nowMs = 1000U + (50U * k);
            in.dataValid = true;
            in.counter = ++k;
            in.speedMps = speedMps;
            in.cornerM = {distanceM, distanceM, 60.0F, 60.0F};
            in.gear = 'D';
            in.throttleKnown = true;
            in.throttlePct = 50U;
            return brake.step(in);
        }
        BrakeOutput hold(float speedMps, float distanceM, uint32_t samples)
        {
            BrakeOutput out;
            for (uint32_t n = 0U; n < samples; ++n) {
                out = step(speedMps, distanceM);
            }
            return out;
        }
    };
    namespace cal = sdv::calibration;
    // the stand: the obstacle 17.3 m ahead; slow, nothing; faster, the throttle eased in part, then most of it; faster still, none and a small brake
    Drive slow;
    Drive middle;
    Drive faster;
    Drive fast;
    const BrakeOutput at30 = slow.hold(30.0F / 3.6F, 17.3F, 60U);
    const BrakeOutput at50 = middle.hold(50.0F / 3.6F, 17.3F, 60U);
    const BrakeOutput at70 = faster.hold(70.0F / 3.6F, 17.3F, 60U);
    const BrakeOutput at80 = fast.hold(80.0F / 3.6F, 17.3F, 60U);
    check(!at30.throttleCut && !at30.braking, "emergency braking: 17.3 m ahead at 30 km/h: nothing");
    check(at50.throttleCut && (at50.throttleScale > 0.7F) && (at50.throttleScale < 0.95F) && !at50.braking,
          "emergency braking: 17.3 m ahead at 50 km/h: the throttle eased a little, no brake");
    check(at70.throttleCut && (at70.throttleScale < 0.3F) && (at70.throttleScale > 0.0F) && !at70.braking,
          "emergency braking: 17.3 m ahead at 70 km/h: most of the throttle gone, no brake");
    check(at80.braking && (at80.brakePct < 15U) && (at80.throttleScale == 0.0F), "emergency braking: 17.3 m ahead at 80 km/h: no throttle and a small brake");
    // the throttle follows the distance, and comes back as soon as the path has been clear for the release time
    Drive ease;
    const BrakeOutput eased = ease.hold(55.0F / 3.6F, 0.5F * (easeFromM(55.0F / 3.6F) + stoppingDistanceM(55.0F / 3.6F)), 3U);
    const BrakeOutput back = ease.hold(55.0F / 3.6F, 60.0F, 1U + static_cast<uint32_t>(cal::kAebClearS * 20.0F));
    check((std::fabs(eased.throttleScale - 0.5F) < 0.02F) && (back.throttleScale == 1.0F) && !back.warning,
          "emergency braking: halfway into the easing, half the throttle; all of it back once the path has been clear for the release time");
    // the floor crash: 35 km/h towards a wall, the readings falling at 2 m/s as they did: eased from where the speed says, braking from the stopping distance
    Drive floor;
    float wall = 30.0F;
    float easedAtM = 0.0F;
    float brakedAtM = 0.0F;
    float fullAtM = 0.0F;
    for (uint32_t n = 0U; (n < 400U) && (wall > 0.5F) && (fullAtM == 0.0F); ++n) {
        const BrakeOutput out = floor.step(9.6F, wall);
        easedAtM = ((easedAtM == 0.0F) && out.throttleCut) ? wall : easedAtM;
        brakedAtM = ((brakedAtM == 0.0F) && out.braking) ? wall : brakedAtM;
        fullAtM = (out.brakePct == 100U) ? wall : fullAtM;
        wall -= 2.0F * 0.05F;
    }
    check((easedAtM >= (easeFromM(9.6F) - 0.3F)) && (brakedAtM >= (stoppingDistanceM(9.6F) - 0.3F)) && (fullAtM >= (cal::kAebMarginM - 0.01F)),
          "emergency braking: towards a wall at 35 km/h the throttle eases from twice the stopping distance, the brake starts at it and is full at the margin");
    // a sensor reading that drops for three samples (the stand at speed): a little less throttle for a moment, no brake
    Drive spiky;
    float lowest = 1.0F;
    bool braked = false;
    for (uint32_t n = 0U; n < 120U; ++n) {
        const BrakeOutput out = spiky.step(40.0F / 3.6F, ((n % 40U) >= 37U) ? 13.7F : 18.7F);
        lowest = (n > 20U) ? std::min(lowest, out.throttleScale) : lowest;
        braked = braked || out.braking;
    }
    check(!braked && (lowest > 0.5F), "emergency braking: a reading that drops from 18.7 to 13.7 m for 3 samples at 40 km/h only eases a little, never brakes");
    // a vehicle ahead at the same speed, 1.2 m away: within the margin, full brake
    Drive tailgate;
    const BrakeOutput tight = tailgate.hold(15.0F, 1.2F, 40U);
    check(tight.braking && (tight.brakePct == 100U), "emergency braking: within the margin, full brake");
    // standing still while something comes closer: nothing
    Drive parked;
    bool still = true;
    for (float d = 10.0F; d > 0.5F; d -= 3.0F * 0.05F) {
        const BrakeOutput out = parked.step(0.0F, d);
        still = still && !out.braking && !out.throttleCut && !out.warning;
    }
    check(still, "emergency braking: standing still while something comes closer: no brake, no throttle eased, no warning");
    // the obstacle goes: the brake ends after the release time
    Drive away;
    static_cast<void>(away.hold(10.0F, 3.0F, 30U));
    const BrakeOutput freed = away.hold(10.0F, 60.0F, 10U);
    check(!freed.braking && !freed.throttleCut, "emergency braking: when the obstacle goes the brake ends and the throttle is back");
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
 * load lasts, and the false demand is written over the remote's after the core's own write; faults in other software are taken to leave the core alone, so
 * those tests only show here that they run and are reported. The Pi imitated is one that takes 1.5 s to have the core back and gives a load above the core its
 * processor: what the boot script and the reserved processor do about that is not in this loop, so tests 20, 22, 61 and 62 (the serial driver and a hang, imitated
 * as the core's end) fail here and are proven on the Pi only. The Linux guest's writes (60) only show here that the test runs.
 * The selection is given after 1 s; 600 s are simulated. */
Run runTests(sdv::injection::Selection selection, Hearing hearing = Hearing::AsSent)
{
    static Region region;   // the shared one: what the fault agent and other readers see
    static Region own;      // what the core decides from
    new (&region) Region();
    new (&own) Region();
    initialise(region);
    std::optional<SafetyCore> core;
    core.emplace(own, region);
    std::optional<Assist> assist;
    assist.emplace();
    std::optional<CommandTiming> timing;
    timing.emplace(0U);
    std::optional<DecisionMemory> memory;
    memory.emplace();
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
    for (uint32_t nowMs = 10U; nowMs <= 600000U; nowMs += 10U) {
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
            new (&own) Region();
            initialise(region);
            core.emplace(own, region);
            assist.emplace();
            timing.emplace(nowMs);
            memory.emplace();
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
            if ((step.start == sdv::injection::PiFault::KillCore) || (step.start == sdv::injection::PiFault::HangCore) ||
                (step.start == sdv::injection::PiFault::KillSerialDriver)) {   // the core ends with its port, or is stopped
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
        if ((nowMs < awayUntilMs) || !timing->due(nowMs, own.motion.sequence.load())) {
            continue;
        }
        Decision decision = decide(own, nowMs, *memory);
        assist->apply(own, nowMs, 0, decision.command);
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
/* A test called on one board of the vehicle set starts on the other by its tag (esp32/common/inject_station.hpp). */
void testInjectStation()
{
    sdv::sim::InjectStation vehicle{1U};
    sdv::sim::InjectStation remote{2U};
    const auto tagOf = [](sdv::sim::InjectStation& station, uint8_t unit, uint32_t nowMs) {
        Frame frame;
        frame.unit = unit;
        frame.type = (unit == 1U) ? 1U : 3U;
        frame.length = (unit == 1U) ? 11U : 5U;
        sdv::injection::Packet packet;
        Frame sent;
        if (!station.apply(frame, nowMs, packet) || (sdv::link::decodeRaw(packet.bytes.data(), packet.size, sent) != sdv::link::DecodeStatus::Ok)) {
            return static_cast<uint16_t>(0xFFFFU);   // held back or damaged
        }
        return sent.testTag;
    };
    check(vehicle.call(5U, 1000U) && !vehicle.call(18U, 1000U) && !remote.call(999U, 1000U), "inject station: a test is called once, and only one that exists");
    const uint16_t tag = tagOf(vehicle, 1U, 1010U);
    check((tag == 5U) && remote.heard(tag, 1010U) && (remote.running() == 5U) && !remote.heard(tag, 1040U), "inject station: the other board starts it when it hears the tag, once");
    sdv::sim::InjectStation caller{1U};
    check(caller.call(18U, 1000U) && !remote.heard(18U, 1050U) && !caller.heard(18U, 1050U), "inject station: a test with nothing to do on the other board leaves it free");
    uint32_t t = 1040U;
    while ((remote.finished(t) == 0U) && (t < 60000U)) {
        t += 30U;
    }
    check((remote.running() == 0U) && !remote.heard(18U, t), "inject station: when it is over, a tag still heard does not start it again");
    check(!remote.heard(0U, t + 30U) && remote.heard(5U, t + 60U), "inject station: heard anew after a frame without a tag, it does");
    sdv::sim::InjectStation silent{2U};
    sdv::sim::InjectStation other{1U};
    static_cast<void>(silent.call(5U, 1000U));   // the remote silent
    static_cast<void>(other.call(5U, 1000U));
    check((tagOf(silent, 2U, 1500U) == 0xFFFFU) && (tagOf(other, 1U, 1500U) == 5U), "inject station: a fault on the remote's frames holds back the remote's and not the vehicle's");
}

/* While driving, only what is part of a test replaces the driver's inputs, and a run calls its tests as the driving allows (esp32/common/driving_run.hpp). */
void testDriving()
{
    namespace inject = sdv::injection;
    const inject::Demands driver{44U, 0U, 12, 'D', false, false};
    const auto during = [&driver](uint16_t test, uint32_t atMs) {
        sdv::sim::InjectStation station{2U};
        static_cast<void>(station.call(test, 1000U));
        return station.demandsFor(driver, 1000U + atMs);
    };
    const inject::Demands obstacle = during(18U, 500U);
    const inject::Demands pedals = during(15U, 2000U);
    const inject::Demands park = during(17U, 500U);
    check((obstacle.throttlePct == 44U) && (obstacle.steeringPct == 12) && (obstacle.gear == 'D'), "driving: a test of a sensor leaves every control to the driver");
    check((pedals.throttlePct == 100U) && (pedals.brakePct == 50U) && (pedals.steeringPct == 12), "driving: only the controls a test changes are replaced");
    check((park.gear == 'P') && (park.throttlePct == 44U), "driving: a gear asked by a test replaces the lever alone");
    sdv::sim::InjectStation idle{2U};
    check(idle.demandsFor(driver, 5000U).throttlePct == 44U, "driving: with no test the driver's demands go as they are");

    const inject::Test* const moving = inject::findTest(18U);
    const inject::Test* const behind = inject::findTest(39U);
    sdv::sim::Situation now{true, 0U, 'D', 0, false};
    const bool stopped = !sdv::sim::situationMet(*moving, now);
    now.speedMmPerS = 5000U;
    const bool going = sdv::sim::situationMet(*moving, now) && !sdv::sim::situationMet(*behind, now);
    now.gear = 'R';
    check(stopped && going && sdv::sim::situationMet(*behind, now), "driving run: a test waits for the speed and gear it starts from");
    sdv::sim::DrivingRun run;
    sdv::sim::Situation still{true, 0U, 'P', 0, false};
    run.begin(1000U);
    uint32_t called = 0U;
    uint32_t skipped = 0U;
    uint32_t done = 0U;
    bool onlyInjecting = true;
    bool movingCalled = false;
    for (uint32_t t = 1000U; (t < 3000000U) && (done == 0U); t += 100U) {
        const sdv::sim::RunEvent event = run.step(still, false, t);
        called += (event.step == sdv::sim::RunStep::Call) ? 1U : 0U;
        skipped += (event.step == sdv::sim::RunStep::Skipped) ? 1U : 0U;
        done += (event.step == sdv::sim::RunStep::Done) ? 1U : 0U;
        if (event.test != nullptr) {
            onlyInjecting = onlyInjecting && sdv::sim::injectsSomething(*event.test);
            movingCalled = movingCalled || ((event.step == sdv::sim::RunStep::Call) && event.test->needsMotion);
        }
    }
    check((done == 1U) && ((called + skipped) == 58U) && onlyInjecting && !movingCalled && (called > 0U) && (skipped > 0U),
          "driving run: standing in Park it goes through the 58 injecting tests, calls those that need nothing and skips the rest");

    // the vehicle alone: its own tests and the Pi's, none of the remote's and none that restarts or hangs the guest, round and round until stopped
    size_t alone = 0U;
    bool aloneRight = true;
    for (const inject::Test& test : inject::kCatalogue) {
        if (sdv::sim::inVehicleAloneRun(test)) {
            ++alone;
            aloneRight = aloneRight && !sdv::sim::hasRemotePart(test) && (test.piFault != inject::PiFault::KillGuest) && (test.piFault != inject::PiFault::FreezeGuest) &&
                         (test.piFault != inject::PiFault::HangGuest) && (test.piFault != inject::PiFault::BusyGuest);
        }
    }
    check((alone == 40U) && aloneRight, "vehicle alone: 40 tests, none needs the remote or restarts the guest");
    sdv::sim::DrivingRun own;
    const sdv::sim::Situation driving{true, 20000U, 'D', 0, false};
    own.begin(1000U, sdv::sim::RunKind::VehicleAlone);
    uint32_t turns = 0U;
    uint32_t ownEnded = 0U;
    bool ownOnly = true;
    uint16_t first = 0U;
    uint32_t t = 1000U;
    for (; (t < 20000000U) && (turns < (2U * 40U)); t += 100U) {
        const sdv::sim::RunEvent event = own.step(driving, false, t);
        ownEnded += (event.step == sdv::sim::RunStep::Done) ? 1U : 0U;
        if ((event.step == sdv::sim::RunStep::Call) || (event.step == sdv::sim::RunStep::Skipped)) {
            ownOnly = ownOnly && sdv::sim::inVehicleAloneRun(*event.test);
            first = (turns == 0U) ? event.test->id : first;
            const bool again = (turns == 40U) && (event.test->id == first);
            turns += ((turns != 40U) || again) ? 1U : 0U;
        }
    }
    check((turns == 80U) && (ownEnded == 0U) && own.active() && ownOnly, "vehicle alone: after the last test it starts again from the first, and never ends by itself");
    own.stop();
    bool quiet = true;
    for (uint32_t u = t; u < (t + 60000U); u += 100U) {
        quiet = quiet && (own.step(driving, false, u).step == sdv::sim::RunStep::Nothing);
    }
    check(quiet && !own.active(), "vehicle alone: stopped, it calls nothing more");
}

/* A stress run grows harder with time, and ends in two tests at once, one on each board. */
void testStress()
{
    namespace inject = sdv::injection;
    sdv::sim::DrivingRun vehicle;
    sdv::sim::DrivingRun remote;
    sdv::sim::Situation easy{true, 20000U, 'D', 0, false};
    vehicle.begin(1000U, sdv::sim::RunKind::Stress, 77U);
    remote.begin(1000U, sdv::sim::RunKind::StressPartner, 91U);
    std::array<uint32_t, 3U> calls{};
    uint32_t partnerEarly = 0U;
    uint32_t partnerCalls = 0U;
    bool guestSpared = true;
    bool pairsSeparate = true;
    bool ended = false;
    uint32_t busyUntil = 0U;
    uint32_t partnerBusyUntil = 0U;
    for (uint32_t t = 1000U; t < 400000U; t += 50U) {
        const uint8_t phase = vehicle.phase(t);
        const sdv::sim::RunEvent a = vehicle.step(easy, t < busyUntil, t);
        const sdv::sim::RunEvent b = remote.step(easy, t < partnerBusyUntil, t);
        if (a.step == sdv::sim::RunStep::Call) {
            ++calls[phase - 1U];
            busyUntil = t + a.test->durationMs;
            guestSpared = guestSpared && (a.test->piFault != inject::PiFault::KillGuest) && (a.test->piFault != inject::PiFault::HangGuest) && (a.test->piFault != inject::PiFault::BusyGuest) &&
                          (a.test->piFault != inject::PiFault::FreezeGuest);
            pairsSeparate = pairsSeparate && ((phase < 3U) || (sdv::sim::hasVehiclePart(*a.test) && !sdv::sim::hasRemotePart(*a.test)));
        }
        if (b.step == sdv::sim::RunStep::Call) {
            ++partnerCalls;
            partnerEarly += (phase < 3U) ? 1U : 0U;
            partnerBusyUntil = t + b.test->durationMs;
            pairsSeparate = pairsSeparate && sdv::sim::hasRemotePart(*b.test) && !sdv::sim::hasVehiclePart(*b.test);
        }
        ended = ended || (a.step == sdv::sim::RunStep::Done);
    }
    check(ended && !vehicle.active() && !remote.active(), "stress: ends by itself after its three phases");
    check((calls[0] > 5U) && (calls[1] > calls[0]), "stress: the tests come closer together in the second phase");
    check((calls[2] > 10U) && (partnerCalls > 10U) && (partnerEarly == 0U) && pairsSeparate, "stress: in the last phase each board runs tests of its own, two at once");
    check(guestSpared, "stress: the tests that restart or hang the guest are left out");
}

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
        {24U, nullptr}, {6U, nullptr}, {1U, nullptr}, {2U, nullptr}, {7U, nullptr}, {19U, nullptr}, {8U, nullptr}, {9U, nullptr},
        {4U, nullptr}, {5U, nullptr}, {10U, nullptr}, {11U, nullptr}, {12U, nullptr}, {13U, nullptr},
        {14U, nullptr}, {15U, nullptr}, {16U, nullptr},
        {17U, nullptr}, {57U, nullptr}, {18U, nullptr}, {39U, nullptr}, {40U, nullptr}, {47U, nullptr}, {41U, nullptr}, {45U, nullptr}, {55U, nullptr}, {56U, nullptr}, {59U, nullptr}, {25U, nullptr}, {26U, nullptr}, {27U, nullptr}, {28U, nullptr},
        {29U, nullptr}, {30U, nullptr}, {31U, nullptr}, {32U, nullptr}, {33U, nullptr}, {34U, nullptr}, {35U, nullptr}, {36U, nullptr}, {37U, nullptr}, {38U, nullptr}, {42U, nullptr}, {43U, nullptr}, {44U, nullptr}, {46U, nullptr}, {58U, nullptr}, {20U, "the commands stopped for longer than the limit"},
        {21U, nullptr}, {22U, "the commands stopped for longer than the limit"}, {23U, nullptr}, {63U, nullptr}, {64U, nullptr}, {48U, nullptr}, {49U, nullptr}, {50U, nullptr}, {51U, nullptr}, {52U, nullptr},
        {53U, nullptr}, {54U, nullptr}, {60U, nullptr}, {62U, "the commands stopped for longer than the limit"}, {61U, "the commands stopped for longer than the limit"}};
    static_assert(sizeof(kExpected) / sizeof(kExpected[0]) == sdv::injection::kTestCount, "a verdict for every test");
    for (const Expected& expected : kExpected) {
        const sdv::injection::Event* const got = all.finished(expected.id);
        const bool asExpected = (got != nullptr) && ((expected.reason == nullptr) ? (got->verdict == Verdict::Pass)
                                                                                 : ((got->verdict == Verdict::Fail) && (std::string(got->reason) == expected.reason)));
        const std::string what = "test " + std::to_string(expected.id) + ": " + ((expected.reason == nullptr) ? "passes" : ("fails, " + std::string(expected.reason))) +
                                 ((got != nullptr) && !asExpected ? std::string(" [got: ") + got->reason + "]" : std::string());
        check(asExpected, what.c_str());
    }
    check(all.done(59U, 4U, 0U), "run -a: fifty-nine pass and four fail against the present core, the four on a Pi as imitated here");
    check((all.finished(20U) != nullptr) && all.finished(20U)->piReported && all.finished(22U)->piReported && (all.finished(20U)->longestGapMs >= 1400U) &&
              (all.finished(21U)->longestGapMs <= 100U),
          "faults in the Pi: reported also by a core that was away; a killed core leaves a gap, a load below its priority none");
    // the counters of a run without the faults inside the Pi: a killed core starts them again from zero
    const Run onLink = runTests(sdv::injection::selectAll() & ~sdv::injection::selectGroup(sdv::injection::Group::Pi) & ~sdv::injection::selectGroup(sdv::injection::Group::Interference));
    check((onLink.refused[at(Reject::DecodeBadCrc)] == 101U) && (onLink.refused[at(Reject::Repeated)] == 100U) && (onLink.refused[at(Reject::BadLength)] == 50U) &&
              (onLink.refused[at(Reject::UnknownType)] == 50U) && (onLink.refused[at(Reject::Old)] == 33U) &&
              (onLink.refused[at(Reject::Late)] == 100U) && (onLink.restarts == 0U) && (onLink.missing == 837U),
          "the faults on the link: the core refused 101 damaged, 100 repeated, 50 short, 50 unknown, 33 replayed and 100 late frames, took none for a restart, and counted 837 missing");
    const sdv::injection::Event* one = all.finished(1U);
    const sdv::injection::Event* silent = all.finished(4U);
    check((one != nullptr) && !one->safeStateSeen && (one->framesAffected == 1U) && (silent != nullptr) && silent->safeStateSeen && (silent->safeStateAfterMs >= 400U) &&
              (silent->safeStateAfterMs <= 550U) && (silent->normalAfterMs >= (3000U + kReturnAfterMs)) && (silent->normalAfterMs <= (3300U + kReturnAfterMs)) && (silent->framesAffected == 100U),
          "results: one damaged frame and no reaction; a silent vehicle, the safe state within 0.55 s and normal again about 1 s after its 3 s of silence");
    std::vector<uint16_t> ids;
    for (const sdv::injection::Test& test : sdv::injection::kCatalogue) {
        ids.push_back(test.id);
    }
    check(all.codes == ids, "test code: whoever reads the region sees each test's number while it runs, in turn, and 0 between");

    const Run loss = runTests(sdv::injection::selectGroup(sdv::injection::Group::Loss));
    check(loss.done(4U, 0U, 0U) && (loss.finished(4U) != nullptr) && (loss.finished(11U) != nullptr) && (loss.finished(1U) == nullptr), "run -g loss: tests 4, 5, 10 and 11 only");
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
    check(standing.done(0U, 0U, 1U) && (std::string(standing.finished(18U)->reason) == "the simulated vehicle was not moving fast enough"),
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
    check((sdv::sim::kUnitVehicle == kUnitVehicle) && (sdv::sim::kUnitRemote == kUnitRemote) && (sdv::sim::kTypeVehicle == kTypeVehicle) &&
              (sdv::sim::kTypeRemoteDemands == kTypeRemoteDemands) && (sdv::sim::kVehicleStateLength == kVehicleStateLength) &&
              (sdv::sim::kVehicleDriveLength == kVehicleDriveLength) && (sdv::sim::kRemoteDemandsLength == kRemoteDemandsLength) &&
              (sdv::sim::kVehicleMotionLength == kVehicleMotionLength) && (sdv::sim::kVehicleStateOffset == kVehicleStateOffset) &&
              (sdv::sim::kVehicleMotionOffset == kVehicleMotionOffset) && (sdv::sim::kVehicleDriveOffset == kVehicleDriveOffset) &&
              (sdv::sim::kVehicleLength == kVehicleLength) && (sdv::sim::kPartState == kPartState) && (sdv::sim::kPartMotion == kPartMotion) &&
              (sdv::sim::kPartDrive == kPartDrive) && (sdv::sim::kMotionSteeringValid == kMotionSteeringValid) &&
              (sdv::sim::kFlagEmergencyBraking == kFlagEmergencyBraking) && (sdv::sim::kFlagEmergencyUnavailable == kFlagEmergencyUnavailable) &&
              (sdv::sim::kFlagStabilityUnavailable == kFlagStabilityUnavailable) && (sdv::sim::kButtonRally == kButtonRally),
          "sim: the simulator and the core agree on units, types and lengths");

    static Region region;
    initialise(region);
    SafetyCore core(region);
    uint32_t counterVehicle = 0;   // one counter per sender, for every frame it sends whatever the type (link_frame.md)
    uint32_t counterRemote = 0;
    bool allMatch = true;
    for (uint32_t nowMs = 0; nowMs < 120000U; nowMs += 250U) {
        const Frame state = sdv::sim::vehicleState(nowMs);
        const Frame drive = sdv::sim::vehicleDrive(nowMs);
        Frame vehicle = sdv::sim::vehicleFrame(state, sdv::sim::vehicleMotion(nowMs), drive, sdv::sim::kPartState | sdv::sim::kPartDrive);
        vehicle.counter = counterVehicle++;
        send(core, vehicle, nowMs);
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
    check(allMatch, "sim: 480 vehicle frames and 480 demands, one of each every 250 ms for 2 minutes, arrive in the region exactly as built");
    uint64_t refusals = 0;
    for (size_t i = 0; i < kRejectCount; ++i) {
        refusals += region.counters.rejected[i].load();
    }
    check((refusals == 0U) && (region.counters.accepted.load() == 2U * 480U) && (region.counters.framesMissing.load() == 0U),
          "sim: nothing refused, nothing missing; the three sources are counted apart");
    check(sdv::sim::vehicleDrive(8000).payload[0] == 'D' && sdv::sim::vehicleDrive(0).payload[0] == 'P' && sdv::link::getLe16(&sdv::sim::vehicleState(0).payload[8]) == 0U,
          "sim: gear sequence starts in Park with no speed (the values are consistent with each other)");
}

/* The lights and the horn from the joystick. */
void testCommandedLights()
{
    DriveCommand command;
    check(commandedLights(command) == 0U, "lights: a command with nothing on lights nothing");
    command.body = static_cast<uint8_t>(kBodyLeftIndicator | kBodyLowBeam | kBodyHorn);
    check(commandedLights(command) == 0x05U, "lights: indicator and low beam pass on in the drive state's bits; the horn is not a light");
    command.body = static_cast<uint8_t>(kBodyRightIndicator | kBodyHighBeam);
    command.brakePct = 1U;
    command.flags = kFlagHazard;
    check(commandedLights(command) == 0x3AU, "lights: right indicator, high beam, the brake lamp while braking, hazard from the flag");
}

/* The infotainment's rear-steering requests: received, counted, and the round trip from the motion sample to the core measured (rear_steer.hpp). */
void testRearLink()
{
    check((rearNumber(rearWord(7U, -123, 0x12345U)) == 7U) && (rearAngle(rearWord(7U, -123, 0x12345U)) == -123) && (rearSource(rearWord(7U, -123, 0x12345U)) == 0x2345U),
          "rear: the request word carries the number, a negative angle and the sample's lower 16 bits");
    check(kRearRequestMaxDeciDeg == 217, "rear: the largest angle asked for is the front's, the wheel table's end");
    RearSteer rear;
    check(!rear.take(rearWord(40U, 10, 1U), 1000U), "rear: what the object holds when the core starts is old");
    for (uint32_t sample = 100U; sample < 110U; ++sample) {
        rear.noteMotion(sample, 1000U + (sample * 30U));
        rear.noteMotion(sample, 9999U);   // the same sample seen again is not a new arrival
    }
    check(rear.take(rearWord(41U, -50, 105U), 1000U + (105U * 30U) + 45U) && (rear.report().ageLastMs == 45U) && (rear.report().requestedDeciDeg == -50),
          "rear: a new request, and its age from its motion sample's arrival");
    check(!rear.take(rearWord(41U, -50, 105U), 5000U) && (rear.report().requests == 1U), "rear: the same word again is not a new request");
    check(rear.take(rearWord(44U, 0, 109U), 1000U + (109U * 30U) + 130U) && (rear.report().gaps == 2U) && (rear.report().late == 1U) && (rear.report().ageMaxMs == 130U),
          "rear: two numbers skipped are counted as missing, and an age over the limit as late");
    check(rear.take(rearWord(45U, 0, 999U), 6000U) && (rear.report().unmatched == 1U) && (rear.report().ageSumMs == 175U),
          "rear: a sample the core does not remember gives no age");
    check(rear.take(rearWord(1U, 0, 109U), 6000U) && (rear.report().gaps == 0xFFFFU - 45U + 2U), "rear: the host's numbers wrap from 0xFFFF to 1");
}

/* The speed averaged over two turns of the speed sensor's shaft (speed_filter.hpp): on frames of the truck on the stand (speed_capture_2026_12_11.inc), and on
 * made-up frames 30 ms apart; then emergency braking on it. */
struct Spread {
    float meanKmh = 0.0F;
    float sdKmh = 0.0F;
};

template <typename Frames>
Spread spreadOf(const Frames& frames, bool averaged)
{
    SpeedFilter filter;
    double sum = 0.0;
    double squares = 0.0;
    std::size_t n = 0U;
    for (std::size_t i = 0U; i < frames.size(); ++i) {
        const float raw = static_cast<float>(frames[i].second) / 1000.0F;
        const float mps = filter.step(true, raw, frames[i].first);
        if (i >= 20U) {   // after the first turn's worth of frames
            const double kmh = static_cast<double>(averaged ? mps : raw) * 3.6;
            sum += kmh;
            squares += kmh * kmh;
            ++n;
        }
    }
    const double mean = sum / static_cast<double>(n);
    return Spread{static_cast<float>(mean), static_cast<float>(std::sqrt(std::max((squares / static_cast<double>(n)) - (mean * mean), 0.0)))};
}

void testSpeedFilter()
{
    for (const auto& [name, raw, averaged] : {std::tuple<const char*, Spread, Spread>{"22", spreadOf(kSteady22, false), spreadOf(kSteady22, true)},
                                              std::tuple<const char*, Spread, Spread>{"37", spreadOf(kSteady37, false), spreadOf(kSteady37, true)}}) {
        std::printf("      speed at %s km/h on the stand: readings %.2f +- %.2f km/h, averaged %.2f +- %.2f km/h\n", name, static_cast<double>(raw.meanKmh),
                    static_cast<double>(raw.sdKmh), static_cast<double>(averaged.meanKmh), static_cast<double>(averaged.sdKmh));
        check((averaged.sdKmh < (raw.sdKmh / 2.0F)) && (std::fabs(averaged.meanKmh - raw.meanKmh) < 0.3F),
              "speed: on the stand's frames the average over two turns halves the ripple at least, and keeps the mean");
    }

    // made-up frames 30 ms apart: 30 km/h with a ripple of +-1 km/h once per turn of the sensor and +-1 km/h once per two turns
    constexpr float kTwoTurnsM = sdv::calibration::kSpeedAverageDistanceM;
    const auto at = [](float kmh, float rippleKmh, uint32_t k) {
        const float base = kmh / 3.6F;
        const float twoTurnsS = kTwoTurnsM / std::max(base, 0.01F);
        const float phase = 6.2831853F * (0.03F * static_cast<float>(k)) / twoTurnsS;
        return std::max(base + ((rippleKmh / 2.0F / 3.6F) * (std::sin(phase) + std::sin(2.0F * phase))), 0.0F);
    };
    SpeedFilter ripple;
    float lowest = 1000.0F;
    float highest = 0.0F;
    for (uint32_t k = 0U; k < 200U; ++k) {
        const float kmh = ripple.step(true, at(30.0F, 2.0F, k), 30U * k) * 3.6F;
        if (k >= 20U) {
            lowest = std::min(lowest, kmh);
            highest = std::max(highest, kmh);
        }
    }
    check((lowest > 29.5F) && (highest < 30.5F), "speed: a ripple of +-2 km/h with one and two turns of the sensor is within +-0.5 km/h after the average");

    // 20 km/h, then 40: reached within two turns at 40 km/h (283 ms), and not at once
    SpeedFilter step;
    float first = 0.0F;
    float later = 0.0F;
    for (uint32_t k = 0U; k < 60U; ++k) {
        const float kmh = step.step(true, ((k < 40U) ? 20.0F : 40.0F) / 3.6F, 30U * k) * 3.6F;
        first = (k == 40U) ? kmh : first;
        later = (k == 50U) ? kmh : later;
    }
    check((first < 30.0F) && (later > 39.9F), "speed: a change from 20 to 40 km/h is reached within two turns (300 ms), not at once");

    // a stop from 30 km/h: 0 within speed.average_max_s
    SpeedFilter stop;
    float stopped = 1.0F;
    for (uint32_t k = 0U; k < 60U; ++k) {
        const float kmh = stop.step(true, (k < 30U) ? (30.0F / 3.6F) : 0.0F, 30U * k) * 3.6F;
        stopped = (k == 30U + 17U) ? kmh : stopped;
    }
    check(stopped < 0.01F, "speed: standing still reads 0 within the longest average (0.5 s)");

    SpeedFilter seen;
    static_cast<void>(seen.step(true, 5.0F, 1000U));
    const float once = seen.step(true, 7.0F, 1030U);
    check((seen.step(true, 7.0F, 1030U) == once) && (seen.step(false, 3.0F, 1060U) == 3.0F) && (seen.step(true, 9.0F, 1090U) == 9.0F),
          "speed: a frame seen again changes nothing; a reading that is not current passes as it is, and the average starts again");

    static Region shownRegion;
    new (&shownRegion) Region();
    initialise(shownRegion);
    SpeedShown shown;
    const bool noneYet = shown.report(shownRegion, 1000U).windowMs == 0U;
    VehicleState moving;
    moving.counter = 1U;
    moving.timestampMs = 5000U;
    moving.speedMmPerS = 8000U;
    moving.flags = 1U;
    publish(shownRegion.vehicle, moving, 1000U);
    const SpeedReport shownFirst = shown.report(shownRegion, 1010U);
    check(noneYet && (shownFirst.speedMmPerS == 8000U) && (shownFirst.windowMs != 0U) && (shown.report(shownRegion, 1000U + kStaleAfterMs + 1U).windowMs == 0U),
          "speed shown: none without a reading, the average with a current one, none again when the reading is old");

    // emergency braking, a standing obstacle 17.2 m ahead (on the stand, 1.43 m of the truck): 60 km/h held warns
    struct Seen {
        bool acted = false;          // warned, eased or braked
        bool unavailable = true;     // reported so on every command
    };
    const auto run = [](uint32_t offUntil) {   // emergency braking switched off for the first `offUntil` steps
        static Region region;
        new (&region) Region();
        initialise(region);
        Assist assist;
        Seen saw;
        for (uint32_t k = 0U; k < 40U; ++k) {
            assist.setEmergencyOff(k < offUntil);
            const uint64_t nowMs = 1000U + (30U * k);
            const bool high = k >= 20U;
            VehicleState v;
            v.counter = k + 1U;
            v.timestampMs = static_cast<uint32_t>(nowMs);
            v.cornerMm = {17200U, 18400U, 60000U, 60000U};
            v.speedMmPerS = high ? 16833U : 7500U;
            v.flags = 1U;
            publish(region.vehicle, v, nowMs);
            DriveState d;
            d.gear = 'D';
            publish(region.drive, d, nowMs);
            RemoteDemands r;
            r.throttlePct = 20U;
            r.gearRequest = 'D';
            publish(region.remote, r, nowMs);
            DriveCommand command;
            command.throttlePct = 20U;
            assist.apply(region, nowMs, 0, command);
            const AssistReport report = assist.report(command);
            saw.acted = saw.acted || (report.emergencyWarning != 0U) || (report.emergencyBraking != 0U) || (command.throttlePct < 20U);
            saw.unavailable = saw.unavailable && (report.emergencyUnavailable != 0U);
        }
        return saw;
    };
    const Seen on = run(0U);
    const Seen off = run(40U);
    const Seen backOn = run(25U);
    check(on.acted && !on.unavailable, "emergency braking: 60 km/h held, an obstacle 17.2 m ahead: it eases and warns");
    check(!off.acted && off.unavailable, "emergency braking switched off: the same drive, nothing done, reported unavailable throughout");
    check(backOn.acted, "emergency braking switched on again: it acts again");
    EmergencySwitch emergency;
    const bool startsOn = !emergency.off();
    const bool notOurs = !emergency.take(requestWord(1U, 1U)) && !emergency.off();   // a run of the fault injection: passed on
    const bool switchedOff = emergency.take(requestWord(2U, kAskEmergencyOff)) && emergency.off();
    const bool stays = !emergency.take(requestWord(3U, 0U)) && emergency.off();   // stop: passed on, still off
    const bool switchedOn = emergency.take(requestWord(4U, kAskEmergencyOn)) && !emergency.off();
    check(startsOn && notOurs && switchedOff && stays && switchedOn,
          "emergency braking switch: on at the start; off and on are the core's own words; the fault injection's words pass and change nothing");
}

/* The rear-steering mode's angle as the core applies it (rear_steer.hpp): as asked while recent, back to the centre otherwise. Steps 20 ms apart. */
void testRearApplied()
{
    constexpr float kReturnDeciDegPerStep = sdv::calibration::kStabilityRearReturnRadps * (1800.0F / 3.14159265F) * 0.02F;
    RearSteer rear;
    static_cast<void>(rear.take(0U, 0U));   // the object's first word, empty
    rear.noteMotion(1U, 1000U);
    check(rear.take(rearWord(1U, -150, 1U), 1060U) && (rear.step(1060U, true) == -150) && (rear.report().applying == 1U),
          "rear: a recent request is applied as asked");
    check((rear.step(1080U, false) > -150) && (rear.report().applying == 0U), "rear: in a safe state it is not applied, and the rear starts back to the centre");
    rear.noteMotion(2U, 1100U);
    check(rear.take(rearWord(2U, 300, 2U), 1100U) && (rear.step(1100U, true) == kRearRequestMaxDeciDeg), "rear: an angle beyond the servo's range is applied at its end");
    check(rear.step(1100U + kRearRequestHoldMs, true) == kRearRequestMaxDeciDeg, "rear: held while the request is recent");
    const int16_t first = rear.step(1120U + kRearRequestHoldMs, true);
    const bool returning = (rear.report().applying == 0U) && (std::fabs(static_cast<float>(kRearRequestMaxDeciDeg - first) - kReturnDeciDegPerStep) < 1.0F);
    int16_t angle = first;
    for (uint64_t t = 1140U + kRearRequestHoldMs; t < 3000U; t += 20U) {
        angle = rear.step(t, true);
    }
    check(returning && (angle == 0), "rear: no new request: back to the centre at the stability control's return rate, and there it stays");
    rear.noteMotion(3U, 3000U);
    check(rear.take(rearWord(3U, 80, 3U), 3000U + kRearRequestMaxAgeMs + 1U) && (rear.step(3000U + kRearRequestMaxAgeMs + 1U, true) == 0),
          "rear: a request computed from a sample older than the limit is not applied");
    check(rear.take(rearWord(4U, 80, 999U), 3200U) && (rear.step(3200U, true) == 0), "rear: nor one from a sample the core does not know");
}

void testBodyControls()
{
    static Region region;
    new (&region) Region();
    initialise(region);
    BodyControls body;
    uint64_t nowMs = 10000U;
    const auto with = [&](uint8_t buttons) {
        RemoteDemands remote;
        remote.buttons = buttons;
        nowMs += 30U;
        publish(region.remote, remote, nowMs);
        DriveCommand command;
        body.apply(region, nowMs, command);
        return command.body;
    };
    check(with(kButtonJoyForward) == 0U, "body: a switch held when the remote is first heard is no push");
    with(0U);
    check((with(kButtonJoyForward) == kBodyLowBeam) && (with(kButtonJoyForward) == kBodyLowBeam) && (with(0U) == kBodyLowBeam), "body: a push forward switches the low beam on, once however long it lasts");
    check((with(kButtonJoyBack) == (kBodyLowBeam | kBodyHighBeam)) && (with(kButtonJoyBack) == (kBodyLowBeam | kBodyHighBeam)) && (with(0U) == (kBodyLowBeam | kBodyHighBeam)),
          "body: with the low beam on, a pull back switches the high beam on, and it stays when the stick is let go");
    check((with(kButtonJoyBack) == kBodyLowBeam) && (with(0U) == kBodyLowBeam), "body: with the low beam on, the next pull back switches it off");
    with(kButtonJoyBack);
    with(0U);
    check(with(kButtonJoyUp) == (kBodyLowBeam | kBodyHighBeam | kBodyLeftIndicator), "body: a push up switches an indicator on");
    with(0U);
    check(with(kButtonJoyDown) == (kBodyLowBeam | kBodyHighBeam | kBodyRightIndicator), "body: a push down switches the other on, and the first off");
    with(0U);
    check(with(kButtonJoyDown) == (kBodyLowBeam | kBodyHighBeam), "body: the same push again switches it off");
    check(with(kButtonJoyForward) == 0U, "body: the low beam switched off puts a latched high beam out");
    with(0U);
    check((with(kButtonJoyBack) == kBodyHighBeam) && (with(kButtonJoyBack) == kBodyHighBeam), "body: with the low beam off, the high beam is lit while the stick is held back");
    check(with(0U) == 0U, "body: and out when the stick is let go (a flash)");
    check(with(kButtonJoyForward) == kBodyLowBeam, "body: the low beam on again, and the high beam stays off");
    with(0U);
    with(kButtonJoyBack);
    with(0U);
    check((with(kButtonHorn) & kBodyHorn) != 0U, "body: the horn sounds while the joystick is pressed");
    check((with(0U) & kBodyHorn) == 0U, "body: and stops with it");
    with(kButtonJoyUp);
    DriveCommand command;
    body.apply(region, nowMs + kStaleAfterMs + 1U, command);
    check(command.body == kBodyLowBeam, "body: the remote lost: indicators, horn and high beam off, the low beam stays");
    nowMs += 5000U;
    check(with(kButtonJoyForward) == kBodyLowBeam, "body: back again, a switch held is no push");
}

/* The infotainment's hazard button (hazard_request.hpp, body_controls.hpp): the requests the core takes, and the hazard lights while the screen or the remote asks. */
void testScreenHazard()
{
    HazardRequests requests;
    bool on = false;
    const bool oldIgnored = !requests.take(hazardWord(7U, true), on);
    const bool taken = requests.take(hazardWord(8U, true), on) && on;
    const bool same = !requests.take(hazardWord(8U, true), on);
    const bool off = requests.take(hazardWord(9U, false), on) && !on;
    const bool junk = !requests.take(0x00090002U, on) && !requests.take(0x00000001U, on);
    check(oldIgnored && taken && same && off && junk, "hazard request: what stands when first seen is old; a new number is taken; values other than on or off are not");

    static Region region;
    new (&region) Region();
    initialise(region);
    RemoteDemands remote;
    publish(region.remote, remote, 1000U);
    BodyControls body;
    const auto lit = [&](uint8_t flags) {
        DriveCommand command;
        command.flags = flags;
        body.apply(region, 1010U, command);
        return (commandedLights(command) & 0x20U) != 0U;
    };
    const bool dark = !lit(0U);
    body.askHazard(true);
    const bool screen = lit(0U);
    body.askHazard(false);
    check(dark && screen && !lit(0U) && lit(kFlagHazard), "hazard lights: lit while the screen asks, out when it asks off; the remote's switch (the command's flag) still lights them");
    body.askHazard(true);
    DriveCommand lost;
    body.apply(region, 1000U + kStaleAfterMs + 1U, lost);
    check((lost.flags & kFlagHazard) != 0U, "hazard lights: the screen's request holds with the remote lost");
}

/* Cruise control: a vehicle that follows its throttle as the simulated one does, and what is around it. */
struct CruiseBench {
    Cruise cruise{};
    CruiseInput in{};
    uint8_t throttle = 0U;
    CruiseBench()
    {
        in.nowMs = 10000U;
        in.dataCurrent = true;
        in.gear = 'D';
        in.speedKmh = 40.0F;
        in.driverThrottlePct = 62U;
    }
    void run(uint32_t forMs, float closingMps = 0.0F)
    {
        for (uint32_t t = 0U; t < forMs; t += 30U) {
            in.nowMs += 30U;
            ++in.distanceCounter;
            in.aheadM -= closingMps * 0.03F;
            throttle = cruise.step(in);
            if (cruise.report().active != 0U) {
                const float demand = static_cast<float>(std::max(throttle, in.driverThrottlePct));
                const float target = demand * 0.648F;
                in.speedKmh += std::max(-0.13F, std::min(target - in.speedKmh, 1.5F));
            }
        }
    }
    void engage()
    {
        run(60U);
        cruise.propose(CruiseAsk::On, 0U);
        run(60U);
        in.driverThrottlePct = 0U;
    }
};

bool near(float value, float wanted, float by) { return std::fabs(value - wanted) <= by; }

void testCruiseHold()
{
    CruiseBench b;
    b.cruise.propose(CruiseAsk::Speed, 50U);
    b.run(60U);
    check(b.cruise.report().active == 0U, "cruise: a speed proposed while it is off engages nothing");
    b.engage();
    check((b.cruise.report().active == 1U) && (b.cruise.report().setKmh == 40U), "cruise: engaged at the present speed");
    b.run(60U);
    check(b.throttle == 62U, "cruise: holds the driver's throttle at engaging, once the driver lets go");
    b.run(20000U);
    check(near(b.in.speedKmh, 40.0F, 1.0F), "cruise: holds it with the driver's throttle released");
    b.cruise.propose(CruiseAsk::Speed, 50U);
    b.run(20000U);
    check((b.cruise.report().setKmh == 50U) && near(b.in.speedKmh, 50.0F, 1.0F), "cruise: a proposed speed is taken and reached");
    check(b.throttle == 78U, "cruise: the held throttle in proportion to the speed aimed at: 62 % x 50 / 40");
    const uint8_t before = b.cruise.report().events;
    b.cruise.propose(CruiseAsk::Speed, 20U);
    b.run(60U);
    check((b.cruise.report().setKmh == 50U) && (b.cruise.report().why == CruiseEnd::Proposal) && (b.cruise.report().events != before), "cruise: a proposal that jumps too far is refused");
    b.cruise.propose(CruiseAsk::Speed, 65U);
    b.run(60U);
    check(b.cruise.report().setKmh == 50U, "cruise: a proposal above the range is refused");
    b.in.driverThrottlePct = 80U;
    b.run(3000U);
    const bool faster = b.in.speedKmh > 51.0F;
    b.in.driverThrottlePct = 0U;
    b.run(20000U);
    check(faster && (b.cruise.report().active == 1U) && near(b.in.speedKmh, 50.0F, 1.0F), "cruise: the driver's larger throttle goes before it, and it holds again after");
    b.cruise.propose(CruiseAsk::Off, 0U);
    b.run(60U);
    check((b.cruise.report().active == 0U) && (b.throttle == 0U) && (b.cruise.report().why == CruiseEnd::Request), "cruise: off on request");
}

void testCruiseEnds()
{
    struct Case {
        const char* what;
        void (*change)(CruiseInput&);
        CruiseEnd why;
    };
    const std::array<Case, 7> cases{{
        {"cruise: the driver's brake ends it, and keeps it from engaging", [](CruiseInput& i) { i.driverBrakePct = 10U; }, CruiseEnd::Brake},
        {"cruise: another gear ends it, and keeps it from engaging", [](CruiseInput& i) { i.gear = 'N'; }, CruiseEnd::Gear},
        {"cruise: emergency braking or its warning ends it, and keeps it from engaging", [](CruiseInput& i) { i.emergency = true; }, CruiseEnd::Braking},
        {"cruise: the stability control acting ends it, and keeps it from engaging", [](CruiseInput& i) { i.stabilityActing = true; }, CruiseEnd::Stability},
        {"cruise: lost data end it, and keep it from engaging", [](CruiseInput& i) { i.dataCurrent = false; }, CruiseEnd::DataLost},
        {"cruise: emergency braking unable to see ends it, and keeps it from engaging", [](CruiseInput& i) { i.blind = true; }, CruiseEnd::Blind},
        {"cruise: below its range it ends, and does not engage", [](CruiseInput& i) { i.speedKmh = 10.0F; }, CruiseEnd::TooSlow},
    }};
    for (const Case& c : cases) {
        CruiseBench b;
        b.engage();
        const bool was = b.cruise.report().active == 1U;
        c.change(b.in);
        b.throttle = b.cruise.step(b.in);
        const bool ended = (b.cruise.report().active == 0U) && (b.throttle == 0U) && (b.cruise.report().why == c.why);
        b.cruise.propose(CruiseAsk::On, 0U);
        b.in.nowMs += 30U;
        b.throttle = b.cruise.step(b.in);
        check(was && ended && (b.cruise.report().active == 0U) && (b.throttle == 0U), c.what);
    }
    CruiseBench held;
    held.engage();
    for (int i = 0; i < 400; ++i) {   // something keeps the vehicle at 25 km/h
        held.in.nowMs += 30U;
        held.in.speedKmh = 25.0F;
        held.throttle = held.cruise.step(held.in);
    }
    check((held.cruise.report().active == 0U) && (held.cruise.report().why == CruiseEnd::NotHeld), "cruise: a speed it cannot hold ends it");
    CruiseBench capped;
    capped.in.driverThrottlePct = 100U;
    capped.engage();
    capped.run(60U);
    check((capped.cruise.report().active == 1U) && (capped.throttle == kMaxThrottlePct), "cruise: never holds more than the core's limit");
}

void testCruiseAdapts()
{
    CruiseBench b;
    b.engage();
    b.run(10000U);
    b.in.aheadM = 35.0F;
    b.run(5000U, 0.8F);   // about 7 % of 40 km/h
    check(((b.cruise.report().flags & kCruiseFollowing) != 0U) && (b.cruise.report().targetKmh <= 38U) && (b.cruise.report().targetKmh >= 36U), "cruise: behind a slightly slower vehicle the speed comes down to it");
    b.run(3000U, 0.0F);
    check((b.cruise.report().flags & kCruiseFollowing) != 0U, "cruise: and stays there while the distance holds");
    b.in.aheadM = 1000.0F;
    b.run(10000U);
    check(((b.cruise.report().flags & kCruiseFollowing) == 0U) && (b.cruise.report().targetKmh == 40U) && (b.cruise.report().setKmh == 40U), "cruise: gone, the set speed returns");
    b.in.aheadM = 38.0F;
    b.run(4000U, 4.0F);
    check(b.cruise.report().targetKmh >= 36U, "cruise: never more than a tenth below the set speed for an obstacle; the rest is emergency braking's");
    b.in.aheadM = 1000.0F;
    b.run(10000U);
    b.in.aheadM = 30.0F;
    b.run(5000U, 0.2F);
    check((b.cruise.report().flags & kCruiseFollowing) == 0U, "cruise: an obstacle closing hardly at all changes nothing");
    b.in.aheadM = 30.0F;
    b.run(3000U);
    b.in.aheadM = 28.5F;   // one reading much nearer than those around it
    b.run(120U);
    b.in.aheadM = 30.0F;
    b.run(3000U);
    check((b.cruise.report().flags & kCruiseFollowing) == 0U, "cruise: a stray reading is not followed");

    CruiseBench hill;
    hill.engage();
    hill.in.pitchValid = true;
    hill.in.pitchDeg = 8.0F;
    hill.run(1000U);
    const bool notYet = (hill.cruise.report().flags & kCruiseClimbing) == 0U;
    hill.run(20000U);
    check(notYet && ((hill.cruise.report().flags & kCruiseClimbing) != 0U) && (hill.cruise.report().targetKmh == 36U), "cruise: uphill the speed may sag, to a tenth below the set speed");
    hill.in.pitchDeg = -8.0F;
    hill.run(15000U);
    check(((hill.cruise.report().flags & kCruiseCharging) != 0U) && ((hill.cruise.report().flags & kCruiseClimbing) == 0U) && (hill.cruise.report().targetKmh == 40U),
          "cruise: downhill it says charging, and aims at the set speed");
}

void testCruiseCommand()
{
    CruiseProposals proposals;
    CruiseAsk what = CruiseAsk::Off;
    uint8_t kmh = 0U;
    check(!proposals.take(cruiseWord(5U, CruiseAsk::On, 0U), what, kmh), "cruise: what stands there when the core first looks is old");
    check(proposals.take(cruiseWord(6U, CruiseAsk::Speed, 45U), what, kmh) && (what == CruiseAsk::Speed) && (kmh == 45U) && !proposals.take(cruiseWord(6U, CruiseAsk::Speed, 45U), what, kmh),
          "cruise: a new word is taken once");
    check(!proposals.take(0x00070900U, what, kmh), "cruise: a word that asks for nothing known is nothing");

    static Region region;
    new (&region) Region();
    initialise(region);
    CruiseControl control;
    const auto cycle = [&](uint64_t nowMs, uint8_t brake, uint8_t throttle) {
        VehicleState v;
        v.speedMmPerS = 11111U;
        v.flags = 1U;
        v.cornerMm = {0xFFFFU, 0xFFFFU, 0xFFFFU, 0xFFFFU};
        publish(region.vehicle, v, nowMs);
        DriveState d;
        d.gear = 'D';
        publish(region.drive, d, nowMs);
        RemoteDemands r;
        r.brakePct = brake;
        r.throttlePct = throttle;
        publish(region.remote, r, nowMs);
        DriveCommand command;
        command.gear = 'D';
        command.brakePct = brake;
        command.throttlePct = throttle;
        control.apply(region, nowMs, CommandMode::Normal, AssistReport{}, command);
        return command;
    };
    cycle(20000U, 0U, 30U);
    control.propose(CruiseAsk::On, 0U);
    cycle(20030U, 0U, 30U);
    const DriveCommand holding = cycle(20060U, 0U, 0U);
    check((control.report().active == 1U) && (control.report().setKmh == 40U) && (holding.throttlePct == 30U),
          "cruise: engaged from the region, the driver's throttle at engaging is held in the command after the driver lets go");
    const DriveCommand braked = cycle(20090U, 40U, 0U);
    check((control.report().active == 0U) && (braked.throttlePct == 0U) && (braked.brakePct == 40U), "cruise: the brake ends it in the same command");
}

}  // namespace

int main()
{
    testSafetyFunctions();
    testBodyControls();
    testScreenHazard();
    testCommandedLights();
    testRearLink();
    testRearApplied();
    testEmergencyCurves();
    testSpeedFilter();
    testCruiseHold();
    testCruiseEnds();
    testCruiseAdapts();
    testCruiseCommand();
    testCommandTiming();
    testSourceReturn();
    testTrim();
    testGearGuard();
    testChecker();
    testRestartRule();
    testLateRule();
    testReferenceRule();
    testCore();
    testSimulatedSignals();
    testControl();
    testSafeStateGear();
    testSafeStateDriver();
    testCommandFrame();
    testSimVehicle();
    testSimBody();
    testRelay();
    testSimNode();
    testClosedLoop();
    testInjectionRules();
    testInjectStation();
    testDriving();
    testStress();
    testInjection();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
