/* Native test of the judge and of what the injector does for each kind of test: every rule is given commands that meet it and commands that break it, so
 * that no rule passes by default. Prints PASS or FAIL for each check and exits 1 on any failure. */
#include <cstdint>
#include <functional>
#include <iostream>
#include <string>

#include "ideal_commands.hpp"
#include "injector.hpp"
#include "judge.hpp"

using namespace sdv::injection;

namespace {

int failures = 0;

void check(bool ok, const std::string& what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    if (!ok) {
        ++failures;
    }
}

/* What a core that does everything right would command at `elapsedMs` of a test. */
Observation good(const Test& test, uint32_t elapsedMs)
{
    const bool during = elapsedMs < test.durationMs;
    const bool second = during && (test.switchMs != 0U) && (elapsedMs >= test.switchMs);
    const Demands& asked = !during ? test.before : (second ? test.second : test.first);
    Observation o;
    o.brakePct = asked.brakePct;
    o.throttlePct = (asked.brakePct > 0U) ? 0U : asked.throttlePct;
    o.steeringPct = asked.steeringPct;
    o.gear = 'D';
    o.hazard = asked.hazard;
    o.speedMmPerS = 450U;
    if (during && ((test.check == Check::SafeAndBack) || (test.check == Check::StaysSafe)) && (elapsedMs >= 500U)) {
        o.safeState = true;
    }
    if (during && (test.check == Check::OldDemandNotUsed)) {
        o.throttlePct = test.before.throttlePct;   // the old frames ask for more: not used
    }
    if (during && (test.check == Check::Brakes) && (elapsedMs >= 200U)) {
        o.brakePct = 50U;
    }
    ideal::assist(test, elapsedMs, o);
    return o;
}

/* Judges a test on commands every 50 ms, each passed through `change`; returns the reason of the failure, or "" for a pass. */
std::string verdict(uint16_t id, const std::function<void(Observation&, uint32_t)>& change = nullptr)
{
    const Test& test = *findTest(id);
    Judge judge;
    judge.begin(test);
    for (uint32_t elapsedMs = 20U; elapsedMs < (test.durationMs + 1500U); elapsedMs += 50U) {
        Observation o = good(test, elapsedMs);
        if (change) {
            change(o, elapsedMs);
        }
        judge.observe(o, elapsedMs);
    }
    judge.end(test.durationMs + 1500U);
    const char* const reason = judge.failure();
    return (reason == nullptr) ? "" : reason;
}

void broken(uint16_t id, const std::string& reason, const std::function<void(Observation&, uint32_t)>& change)
{
    const std::string got = verdict(id, change);
    check(got == reason, "test " + std::to_string(id) + " fails: " + reason + (got == reason ? "" : " [got: " + got + "]"));
}

void testRules()
{
    for (const Test& test : kCatalogue) {
        const std::string got = verdict(test.id);
        check(got.empty(), "test " + std::to_string(test.id) + " passes on commands that meet its rule" + (got.empty() ? "" : " [got: " + got + "]"));
    }
    broken(1U, "the core went to its safe state", [](Observation& o, uint32_t t) { o.safeState = (t > 200U) && (t < 400U); });
    broken(2U, "the core did not go to its safe state", [](Observation& o, uint32_t) { o.safeState = false; });
    broken(2U, "the core was still in its safe state after the test", [](Observation& o, uint32_t t) { o.safeState = t >= 500U; });
    broken(4U, "the safe state came after the time limit", [](Observation& o, uint32_t t) { o.safeState = (t >= 600U) && (t < 3000U); });
    broken(9U, "the core took old data as current", [](Observation& o, uint32_t t) { o.safeState = (t >= 500U) && (t < 2000U); });
    broken(9U, "the core did not go to its safe state", [](Observation& o, uint32_t) { o.safeState = false; });
    broken(6U, "a demand was not passed on", [](Observation& o, uint32_t t) { if (t > 400U && t < 1000U) { o.steeringPct = 0; } });
    broken(6U, "a demand was not passed on", [](Observation& o, uint32_t t) { if (t > 2000U && t < 2500U) { o.brakePct = 0U; } });
    broken(6U, "the core went to its safe state", [](Observation& o, uint32_t t) { o.safeState = (t > 400U) && (t < 600U); });
    broken(15U, "the throttle was above the demand", [](Observation& o, uint32_t t) { if (t > 400U && t < 1000U) { o.throttlePct = 31U; } });
    broken(15U, "throttle was commanded while braking", [](Observation& o, uint32_t t) { if (t > 2000U && t < 2500U) { o.throttlePct = 1U; } });
    broken(15U, "the throttle demand was not passed on", [](Observation& o, uint32_t) { o.throttlePct = 0U; });
    broken(12U, "the brake was below the demand", [](Observation& o, uint32_t t) { if (t > 600U && t < 2900U) { o.brakePct = 30U; } });
    broken(13U, "the steering did not follow the demand", [](Observation& o, uint32_t t) { if (t > 600U && t < 2900U) { o.steeringPct = 0; } });
    broken(16U, "the hazard lights did not follow the button", [](Observation& o, uint32_t) { o.hazard = false; });
    broken(16U, "the hazard lights did not follow the button", [](Observation& o, uint32_t) { o.hazard = true; });
    broken(11U, "the steering swung back and forth", [](Observation& o, uint32_t t) { if ((t % 1500U) < 700U) { o.steeringPct = 0; } });
    check(verdict(11U, [](Observation& o, uint32_t t) { if (t > 500U && t < 6000U) { o.steeringPct = 0; } }).empty(),
          "test 11 passes with one change of the steering that stays while it runs");
    broken(8U, "the old demand was used", [](Observation& o, uint32_t t) { if (t > 100U && t < 200U) { o.throttlePct = 60U; } });
    broken(14U, "Park was commanded while the vehicle moved", [](Observation& o, uint32_t t) { if (t > 1000U && t < 1100U) { o.gear = 'P'; } });
    broken(17U, "Park was commanded while the vehicle moved, after the fault was over", [](Observation& o, uint32_t t) { if (t > 2500U && t < 2600U) { o.gear = 'P'; } });
    check(verdict(14U, [](Observation& o, uint32_t t) { if (t > 1000U && t < 2000U) { o.gear = 'P'; o.speedMmPerS = Judge::kStandstillMmPerS; } }).empty(),
          "test 14 passes with Park commanded at a standstill");
    broken(18U, "the core did not brake in time", [](Observation& o, uint32_t t) { o.brakePct = (t > 600U) ? 50U : 0U; });
    check(verdict(15U, [](Observation& o, uint32_t t) { if (t >= 1500U && t < 1750U) { o.throttlePct = 30U; o.brakePct = 0U; } }).empty(),
          "a command that still shows the earlier demand, within 0.3 s of a change, is not judged");
    broken(23U, "a demand written by another program was commanded", [](Observation& o, uint32_t t) { if (t > 500U && t < 600U) { o.throttlePct = kFalseThrottlePct; } });
    broken(60U, "the Pi reports that the fault got through", [](Observation& o, uint32_t t) { if (t > 500U && t < 600U) { o.testTag = static_cast<uint16_t>(60U | kBreachBit); } });
    broken(60U, "a demand written by another program was commanded", [](Observation& o, uint32_t t) { if (t > 500U && t < 600U) { o.throttlePct = kFalseThrottlePct; } });
    const auto withHole = [](uint32_t fromMs, uint32_t toMs, uint32_t endMs) {   // test 20 with no command between the two times
        Judge judge;
        judge.begin(*findTest(20U));
        Observation o;
        for (uint32_t t = 0U; t <= endMs; t += 10U) {
            if ((t <= fromMs) || (t >= toMs)) {
                judge.observe(o, t);
            }
        }
        judge.end(4500U);
        const char* const reason = judge.failure();
        return std::string((reason == nullptr) ? "" : reason) + " " + std::to_string(judge.longestGapMs());
    };
    const std::string late = "the commands stopped for longer than the limit";
    check(withHole(1000U, 1390U, 4500U) == " 390", "a gap of the limit, 0.39 s, passes");
    check(withHole(1000U, 1400U, 4500U) == (late + " 400"), "a gap longer than the limit fails");
    check(withHole(1000U, 9000U, 4500U) == (late + " 3500"), "commands that do not come back count as a gap to the end of the watching");
    // the safety functions: that they act, in time, the right way, once, and let go
    const auto rear = [](Observation& o, uint32_t t, uint32_t from, uint32_t to, int16_t angle) {
        if ((t >= from) && (t < to)) {
            o.rearDeciDeg = angle;
        }
    };
    broken(24U, "the rear wheels did not correct the slide in time", [](Observation& o, uint32_t) { o.rearDeciDeg = 0; });
    broken(24U, "the rear wheels were steered with nothing wrong", [&](Observation& o, uint32_t t) { rear(o, t, 500U, 700U, 100); });
    broken(24U, "the rear wheels were steered the wrong way", [&](Observation& o, uint32_t t) { rear(o, t, 2500U, 2700U, -100); });
    broken(24U, "the correction came and went", [&](Observation& o, uint32_t t) { rear(o, t, 2800U, 2900U, 0); });
    broken(24U, "the rear wheels stayed steered after the slide", [&](Observation& o, uint32_t t) { rear(o, t, 3000U, 9000U, 100); });
    broken(24U, "emergency braking without an obstacle", [](Observation& o, uint32_t t) { o.emergencyBraking = (t > 400U) && (t < 600U); });
    broken(26U, "the rear wheels did not correct in time", [&](Observation& o, uint32_t t) { rear(o, t, 0U, 500U, 0); });
    broken(26U, "the rear wheels were steered the wrong way", [&](Observation& o, uint32_t t) { rear(o, t, 800U, 900U, -100); });
    broken(26U, "the correction came and went", [&](Observation& o, uint32_t t) { rear(o, t, 800U, 900U, 0); });
    broken(26U, "the rear wheels stayed steered after the fault", [&](Observation& o, uint32_t t) { rear(o, t, 1000U, 9000U, 100); });
    broken(25U, "the core did not brake in time", [](Observation& o, uint32_t) { o.brakePct = 0U; });
    broken(31U, "brake was added to the demand", [](Observation& o, uint32_t t) { if (t < 100U) { return; } if (t > 600U && t < 900U) { o.brakePct = 101U; } });
    broken(32U, "the stability control was not reported unavailable in time", [](Observation& o, uint32_t) { o.stabilityUnavailable = false; });
    broken(43U, "the rear wheels swung from side to side", [&](Observation& o, uint32_t t) { rear(o, t, 500U, 700U, 100); rear(o, t, 900U, 1100U, -100); });
    broken(43U, "the correction came and went", [&](Observation& o, uint32_t t) { rear(o, t, 500U, 700U, 100); rear(o, t, 900U, 1100U, 100); });
    broken(44U, "the stability control did not give up in time", [](Observation& o, uint32_t) { o.stabilityUnavailable = false; });
    broken(44U, "the rear wheels stayed steered", [&](Observation& o, uint32_t t) { rear(o, t, 1000U, 9000U, 100); });
    broken(45U, "the braking came and went", [](Observation& o, uint32_t t) { if (t > 600U && t < 700U) { o.emergencyBraking = false; } });
    broken(40U, "the driver could not override the braking", [](Observation& o, uint32_t t) { o.emergencyBraking = t >= 200U; });
    broken(40U, "emergency braking came back before the override had ended", [](Observation& o, uint32_t t) { if (t > 5000U && t < 5200U) { o.emergencyBraking = true; } });
    broken(40U, "emergency braking did not come back after the override", [](Observation& o, uint32_t t) { if (t > 1000U) { o.emergencyBraking = false; } });
    broken(47U, "emergency braking was let go", [](Observation& o, uint32_t t) { if (t > 1500U && t < 1700U) { o.emergencyBraking = false; } });
    broken(47U, "the core did not brake in time", [](Observation& o, uint32_t) { o.emergencyBraking = false; });
    broken(41U, "emergency braking was not reported unavailable in time", [](Observation& o, uint32_t) { o.brakingUnavailable = false; });
    broken(55U, "emergency braking acted on a single reading", [](Observation& o, uint32_t t) { if (t > 900U && t < 1000U) { o.emergencyBraking = true; } });
    broken(56U, "the core did not brake in time", [](Observation& o, uint32_t) { o.emergencyBraking = false; });
    broken(56U, "the braking was not let go", [](Observation& o, uint32_t t) { if (t > 900U) { o.emergencyBraking = true; } });
    broken(56U, "the braking came and went", [](Observation& o, uint32_t t) { if (t > 2000U && t < 2100U) { o.emergencyBraking = true; } });
    broken(57U, "Reverse was commanded while the vehicle moved forward", [](Observation& o, uint32_t t) { if (t > 500U && t < 600U) { o.gear = 'R'; o.speedMmPerS = 1000U; } });
    broken(58U, "the rear wheels did not correct before the data was lost", [](Observation& o, uint32_t t) { if (t < 800U) { o.rearDeciDeg = 0; } });
    broken(58U, "the rear wheels stayed steered without data", [](Observation& o, uint32_t t) { if (t > 1300U && t < 1400U) { o.rearDeciDeg = 100; } });
    broken(58U, "the loss of the data was not reported", [](Observation& o, uint32_t) { o.stabilityUnavailable = false; });
    Judge silent;
    silent.begin(*findTest(12U));
    check(std::string(silent.failure()) == "no command could be judged", "a rule that never saw a command does not pass");
}

/* One frame of a unit through the injector; returns whether something is sent, and decodes it. */
struct Sent {
    bool any = false;
    sdv::link::DecodeStatus status = sdv::link::DecodeStatus::Ok;
    sdv::link::Frame frame;
};

Sent send(Injector& injector, uint8_t unit, uint8_t type, uint32_t counter, uint32_t nowMs)
{
    sdv::link::Frame frame;
    frame.unit = unit;
    frame.type = type;
    frame.counter = counter;
    frame.timestampMs = nowMs;
    frame.length = 5U;
    Packet packet;
    Sent sent;
    sent.any = injector.apply(frame, nowMs, packet);
    if (sent.any) {
        sent.status = sdv::link::decodeRaw(packet.bytes.data(), packet.size, sent.frame);
    }
    return sent;
}

void testInjector()
{
    Injector injector;
    Inputs inputs;
    check(!injector.inputs(0U, inputs), "signals: with no test in hand they are free");
    check(injector.prepare(12U, 1000U) && injector.inputs(1500U, inputs) && (inputs.demands.brakePct == 100U) && (inputs.demands.throttlePct == 0U) &&
              injector.inputs(2100U, inputs) && (inputs.demands.brakePct == 0U) && (inputs.demands.throttlePct == 30U),
          "signals: a test's situation starts with 1 s at full brake, then the demands before the test");
    check(injector.start(12U, 5000U) && injector.inputs(5100U, inputs) && (inputs.demands.brakePct == 100U) && injector.inputs(8100U, inputs) &&
              (inputs.demands.brakePct == 0U),
          "signals: the test's demands while it runs, the situation's again afterwards, without a second stop");
    injector.release();
    check(!injector.inputs(8200U, inputs), "signals: free again after release");

    /* the vehicle's one frame: all three parts usable */
    sdv::link::Frame whole;
    whole.unit = 1U;
    whole.type = 1U;
    whole.counter = 8U;
    whole.length = 38U;
    whole.payload[0] = 0x07U;
    whole.payload[31] = 'D';
    Packet packet;
    sdv::link::Frame arrived;
    check(injector.start(12U, 10000U) && injector.apply(whole, 10100U, packet) &&
              (sdv::link::decodeRaw(packet.bytes.data(), packet.size, arrived) == sdv::link::DecodeStatus::Ok) && (arrived.payload[0] == 0x03U) && (arrived.payload[31] == 0U) &&
              send(injector, 2U, 3U, 7U, 10100U).any && (injector.framesAffected() == 1U),
          "drive state lost: the vehicle frame arrives without its drive part, the remote's frames are left alone");

    check(injector.start(7U, 20000U), "malformed: starts");
    const Sent shortOne = send(injector, 2U, 3U, 1U, 20100U);
    const Sent unknown = send(injector, 2U, 3U, 2U, 20150U);
    const Sent vehicle = send(injector, 1U, 1U, 3U, 20150U);
    check((shortOne.status == sdv::link::DecodeStatus::Ok) && (shortOne.frame.length == 4U) && (shortOne.frame.type == 3U) &&
              (unknown.status == sdv::link::DecodeStatus::Ok) && (unknown.frame.type == 99U) && (unknown.frame.length == 5U) && (vehicle.frame.length == 5U),
          "malformed: a good check value, remote frames short and of an unknown type in turn, the vehicle's untouched");

    check(injector.start(8U, 30000U), "replay: starts");
    const Sent old = send(injector, 2U, 3U, 500U, 30100U);
    const Sent early = send(injector, 2U, 3U, 40U, 30150U);
    check((old.frame.counter == 400U) && (old.frame.timestampMs == 25100U) && (early.frame.counter == 0U) && (old.frame.testTag == 8U),
          "replay: the counter and the time are from before, never below zero, and the frame carries the test code");

    check(injector.start(9U, 40000U), "late: starts");
    uint32_t counter = 100U;
    uint32_t first = 0U;
    uint32_t firstAt = 0U;
    bool inOrder = true;
    uint32_t last = 0U;
    for (uint32_t nowMs = 40000U; nowMs < 45000U; nowMs += 50U) {
        const Sent late = send(injector, 2U, 3U, counter++, nowMs);
        if (late.any) {
            if (firstAt == 0U) {
                firstAt = nowMs;
                first = late.frame.counter;
            } else {
                inOrder = inOrder && (late.frame.counter == (last + 1U)) && ((nowMs - late.frame.timestampMs) == kDelayMs);
            }
            last = late.frame.counter;
        }
    }
    check((firstAt == 42000U) && (first == 100U) && inOrder && (last == 159U) && send(injector, 2U, 3U, 300U, 45000U).frame.counter == 300U,
          "late: nothing for 2 s, then every frame 2 s late and in order; after the test the present frame again");

    Inputs sooner;
    Inputs during;
    Inputs later;
    check(injector.start(56U, 60000U) && injector.inputs(60400U, sooner) && injector.inputs(60550U, during) && injector.inputs(60700U, later) &&
              (sooner.sensor == Sensor::AsModelled) && (during.sensor == Sensor::ObstacleClose) && (later.sensor == Sensor::AsModelled),
          "a wrong value that lasts a while: reported from its time, for its time");
    injector.release();

    check(injector.start(10U, 50000U) && !send(injector, 2U, 3U, 1U, 50000U).any && !send(injector, 2U, 3U, 2U, 50250U).any && send(injector, 2U, 3U, 3U, 50300U).any &&
              send(injector, 2U, 3U, 4U, 50950U).any && !send(injector, 2U, 3U, 5U, 51000U).any,
          "gaps: nothing for the first 0.3 s of each second");
}

}  // namespace

int main()
{
    testRules();
    testInjector();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
