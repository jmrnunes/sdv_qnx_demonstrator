/* Native test of the safety core's receive logic (qnx/safety_core/README.md). Prints PASS or FAIL for each check and exits 1 on any failure.
 * The frames are built with the link code, which the link tests check against an independent implementation, so what is tested here is the core's
 * own part: the pairing and type rules, the counter and timestamp rules, the publishing and the counters. */
#include <cstdint>
#include <iostream>
#include <vector>

#include "frame.hpp"
#include "frame_checker.hpp"
#include "safety_core.hpp"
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

Frame vehicleFrame(uint32_t counter, uint32_t timestampMs, uint16_t speedMmPerS = 500U)
{
    Frame f;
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

    send(core, vehicleFrame(1, 100, 1234), 5000U);
    check(readConsistent(region.vehicle, state, at) && (state.counter == 1U) && (state.speedMmPerS == 1234U) && (state.cornerMm[3] == 1003U) && (state.flags == 1U) &&
              (at == 5000U),
          "core: an accepted vehicle frame is published with its values and the host time");
    send(core, gatewayFrame(1, 100), 5100U);
    GatewayStatus gateway;
    check(readConsistent(region.gateway, gateway, at) && (gateway.queued == 7U) && (gateway.droppedQueueFull == 8U) && (gateway.droppedUsbFull == 9U) && (at == 5100U),
          "core: the gateway's status frame goes to its own slot");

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

}  // namespace

int main()
{
    testChecker();
    testCore();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
