/* Native test of the auditor (qnx/auditor/README.md). Prints PASS or FAIL for each check and exits 1 on any failure. The first part drives a region by hand, the
 * way the core would; the last part runs the real core logic, the simulated vehicle and the auditor together, and then breaks things on purpose. */
#include <cstdint>
#include <iostream>
#include <new>
#include <string>
#include <vector>

#include "auditor.hpp"
#include "control_logic.hpp"
#include "flaw_recorder.hpp"
#include "frame.hpp"
#include "safety_core.hpp"
#include "sim_signals.hpp"
#include "vehicle_state.hpp"

using namespace sdv::auditor;
using namespace sdv::core;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    if (!ok) {
        ++failures;
    }
}

Region& freshRegion()
{
    static Region region;
    new (&region) Region();
    initialise(region);
    return region;
}

size_t count(const std::vector<Event>& events, const char* kind)
{
    size_t n = 0;
    for (const Event& e : events) {
        n += (e.kind == kind) ? 1U : 0U;
    }
    return n;
}

bool has(const std::vector<Event>& events, const char* kind, const char* textInDetail)
{
    for (const Event& e : events) {
        if ((e.kind == kind) && (e.detail.find(textInDetail) != std::string::npos)) {
            return true;
        }
    }
    return false;
}

void publishAll(Region& region, uint64_t atMs, uint32_t counter)
{
    VehicleState v;
    v.counter = counter;
    publish(region.vehicle, v, atMs);
    DriveState d;
    d.counter = counter;
    publish(region.drive, d, atMs);
    RemoteDemands r;
    r.counter = counter;
    publish(region.remote, r, atMs);
}

void bump(std::atomic<uint64_t>& counter, uint64_t by = 1U)
{
    counter.store(counter.load() + by);
}

std::vector<Event> look(Auditor& auditor, const Region& region, uint64_t nowMs)
{
    std::vector<Event> events;
    auditor.observe(region, nowMs, events);
    return events;
}

void testByHand()
{
    Region& region = freshRegion();
    Auditor auditor;
    std::vector<Event> e = look(auditor, region, 1000);
    check((e.size() == 1U) && (e[0].kind == "attached"), "first look: only `attached`, the counters become the baseline");

    bump(region.counters.rejected[static_cast<size_t>(Reject::Repeated)], 3U);
    bump(region.counters.framesMissing, 2U);
    bump(region.counters.senderRestarts);
    bump(region.counters.commandWriteFailures);
    e = look(auditor, region, 1020);
    check(has(e, "refused", "repeated counter") && has(e, "refused", "+3 (total 3)") && has(e, "frames_missing", "+2") && has(e, "sender_restart", "+1") &&
              has(e, "command_write_failed", "+1"),
          "counter changes become events with the amount and the total: refusals by reason, frames missing, sender restarts, failed command writes");
    e = look(auditor, region, 1040);
    check(e.empty(), "nothing changed: no event");

    region.counters.commandMode.store(1U);
    e = look(auditor, region, 1060);
    check(has(e, "command_mode", "normal -> remote stale"), "a change of the core's command mode is an event");

    LastFrame tagged;
    tagged.testTag = 12;
    tagged.unit = 1;
    tagged.type = 1;
    tagged.counter = 99;
    tagged.timestampMs = 5000;
    publish(region.lastFrame, tagged, 1070);
    e = look(auditor, region, 1080);
    check(has(e, "test_tag", "0 -> 12") && has(e, "test_tag", "counter 99") && has(e, "test_tag", "sender time 5000"), "a new test tag is an event with the unit, counter and sender time that join it to an injection record");
    check(look(auditor, region, 1100).empty(), "the same tag again: no event");
    // the core's slot holds whatever unit's frame came last: a unit without a test must not look like the end of another unit's test
    sdv::core::LastFrame other;
    other.unit = 0;
    other.counter = 3;
    publish(region.lastFrame, other, 1120);
    check(look(auditor, region, 1130).empty(), "a frame of another unit without a tag, between two tagged ones: no event");
    tagged.counter = 100;
    publish(region.lastFrame, tagged, 1140);
    check(look(auditor, region, 1150).empty(), "the tagged unit again, with the same tag: no event");
    tagged.testTag = 0;
    tagged.counter = 101;
    publish(region.lastFrame, tagged, 1160);
    e = look(auditor, region, 1170);
    check(has(e, "test_tag", "12 -> 0") && has(e, "test_tag", "counter 101"), "the tagged unit's tag going back to 0 is an event");
}

void testCoreRestart()
{
    Region& region = freshRegion();
    Auditor auditor;
    look(auditor, region, 1000);
    bump(region.counters.accepted, 500U);
    bump(region.counters.commandsSent, 100U);
    bump(region.counters.rejected[static_cast<size_t>(Reject::DecodeBadCrc)], 2U);
    look(auditor, region, 1020);
    // the core is killed and started again: a fresh region, with a few refusals already
    new (&region) Region();
    initialise(region);
    bump(region.counters.accepted, 5U);
    bump(region.counters.rejected[static_cast<size_t>(Reject::DecodeBadCrc)], 1U);
    const std::vector<Event> e = look(auditor, region, 1040);
    check(has(e, "core_restarted", "accepted 500 -> 5") && has(e, "refused", "bad CRC") && has(e, "refused", "+1 (total 1)"),
          "a core that starts again (its counters go down) is `core_restarted`, and what its new counters show is reported from zero, not hidden by the old baseline");
}

/* A replugged gateway: it and the core start again together, so every source counts from the beginning and the new core has no sender restart to count. */
void testCoreAndSenderRestart()
{
    Region& region = freshRegion();
    Auditor auditor;
    GatewayStatus gateway;
    gateway.counter = 900;
    publishAll(region, 1000, 40000);
    publish(region.gateway, gateway, 1000);
    bump(region.counters.accepted, 500U);
    look(auditor, region, 1000);
    new (&region) Region();
    initialise(region);
    std::vector<Event> e = look(auditor, region, 1020);   // the new region, before anything is published in it
    gateway.counter = 2;
    publishAll(region, 1040, 3);
    publish(region.gateway, gateway, 1040);
    bump(region.counters.accepted, 4U);
    for (const Event& ev : look(auditor, region, 1040)) {
        e.push_back(ev);
    }
    check((count(e, "core_restarted") == 1U) && (count(e, "counter_backwards") == 0U),
          "the core and the sender start again together (the new region's counters are lower than the old one's): `core_restarted` only, no counter going backwards");
    publishAll(region, 1060, 1);
    bump(region.counters.accepted, 1U);
    check(count(look(auditor, region, 1060), "counter_backwards") == 3U, "and a counter that goes down inside the new region is still a finding");

    // the same when the first look after the restart already finds the sources published
    Region& region2 = freshRegion();
    Auditor second;
    publishAll(region2, 1000, 40000);
    bump(region2.counters.accepted, 500U);
    look(second, region2, 1000);
    new (&region2) Region();
    initialise(region2);
    publishAll(region2, 1040, 3);
    bump(region2.counters.accepted, 4U);
    const std::vector<Event> together = look(second, region2, 1040);
    check((count(together, "core_restarted") == 1U) && (count(together, "counter_backwards") == 0U), "also when one look finds the restart and the new counters at once");
}

void testSources()
{
    Region& region = freshRegion();
    Auditor auditor;
    publishAll(region, 1000, 1);
    look(auditor, region, 1000);
    check(look(auditor, region, 1400).empty(), "sources 400 ms old are current");
    std::vector<Event> e = look(auditor, region, 1600);
    check((count(e, "source_stale") == 3U) && has(e, "source_stale", "source=remote"), "sources older than 500 ms become stale, one event for each");
    check(look(auditor, region, 1700).empty(), "a stale source is reported once, not on every look");
    publishAll(region, 1800, 2);
    e = look(auditor, region, 1810);
    check(count(e, "source_fresh") == 3U, "a source that is published again is reported fresh");

    VehicleState v;
    v.counter = 1;
    publish(region.vehicle, v, 1900);
    e = look(auditor, region, 1910);
    check(has(e, "counter_backwards", "source=vehicle counter 1 after 2"), "a counter that goes down with no sender restart counted is a finding");
    bump(region.counters.senderRestarts);
    v.counter = 1000;
    publish(region.vehicle, v, 1920);
    v.counter = 3;
    publish(region.vehicle, v, 1930);
    e = look(auditor, region, 1940);   // the restart counter went up between the looks: the drop is explained
    check(count(e, "counter_backwards") == 0U, "the same drop with a sender restart counted is not a finding");
}

void testCoreLiveness()
{
    Region& region = freshRegion();
    Auditor auditor;
    look(auditor, region, 1000);
    std::vector<Event> noCommands;
    for (uint64_t t = 1020; t < 3000; t += 20) {
        publishAll(region, t, static_cast<uint32_t>(t));
        for (const Event& ev : look(auditor, region, t)) {
            noCommands.push_back(ev);
        }
    }
    check(count(noCommands, "core_stalled") == 0U, "a core fed a test stream writes no commands and is not judged on them (2 s, no stall event)");
    std::vector<Event> all;
    uint64_t t = 3000;
    for (; t < 3500; t += 20) {   // a running core: a command every 50 ms
        publishAll(region, t, static_cast<uint32_t>(t));
        if ((t % 60U) == 0U) {
            bump(region.counters.commandsSent);
        }
        for (const Event& ev : look(auditor, region, t)) {
            all.push_back(ev);
        }
    }
    check(count(all, "core_stalled") == 0U, "a core that writes commands is not reported as stalled");
    for (; t < 4000; t += 20) {   // it stops
        publishAll(region, t, static_cast<uint32_t>(t));
        for (const Event& ev : look(auditor, region, t)) {
            all.push_back(ev);
        }
    }
    check(count(all, "core_stalled") == 1U, "commands that stop for longer than 250 ms are one `core_stalled` event");
    bump(region.counters.commandsSent);
    publishAll(region, t, static_cast<uint32_t>(t));
    check(count(look(auditor, region, t), "core_resumed") == 1U, "and `core_resumed` when they start again");
}

void testIndependentCheck()
{
    Region& region = freshRegion();
    Auditor auditor;
    look(auditor, region, 1000);
    std::vector<Event> all;
    uint64_t t = 1020;
    for (; t < 2000; t += 20) {   // everything current, the core writes commands, mode normal
        publishAll(region, t, static_cast<uint32_t>(t));
        bump(region.counters.commandsSent);
        for (const Event& ev : look(auditor, region, t)) {
            all.push_back(ev);
        }
    }
    check((count(all, "safe_state_missing") == 0U) && (count(all, "safe_state_stuck") == 0U), "everything current and the mode normal: no finding");
    // the remote goes silent but the core keeps saying `normal`: a defect the auditor must see on its own
    VehicleState v;
    DriveState d;
    for (; t < 3500; t += 20) {
        v.counter = static_cast<uint32_t>(t);
        publish(region.vehicle, v, t);
        d.counter = static_cast<uint32_t>(t);
        publish(region.drive, d, t);
        bump(region.counters.commandsSent);
        for (const Event& ev : look(auditor, region, t)) {
            all.push_back(ev);
        }
    }
    check((count(all, "safe_state_missing") == 1U) && has(all, "safe_state_missing", "still normal"), "the remote is silent for 1.5 s and the core still says normal: `safe_state_missing`, once");

    // the other way: every input current but the core stays in a safe state
    Region& region2 = freshRegion();
    Auditor second;
    look(second, region2, 1000);
    region2.counters.commandMode.store(1U);
    std::vector<Event> stuck;
    for (uint64_t u = 1020; u < 3700; u += 20) {
        publishAll(region2, u, static_cast<uint32_t>(u));
        bump(region2.counters.commandsSent);
        for (const Event& ev : look(second, region2, u)) {
            stuck.push_back(ev);
        }
    }
    check(count(stuck, "safe_state_stuck") == 1U, "every input current and the core stays in a safe state for over 1.9 s: `safe_state_stuck`, once");
}

/* The real core, the real command rules, the simulated vehicle and the auditor together. */
void testWithTheRealCore()
{
    Region& region = freshRegion();
    SafetyCore core(region);
    sdv::sim::SimVehicle vehicle;
    Auditor auditor;
    std::vector<Event> all;
    uint32_t counterVehicle = 0;
    uint32_t counterRemote = 0;
    uint32_t commandCounter = 0;
    bool remoteSilent = false;
    auto feed = [&](const sdv::link::Frame& frame, uint64_t nowMs) {
        uint8_t wire[sdv::link::kMaxWireSize];
        const size_t size = sdv::link::encodeWire(frame, wire, sizeof(wire));
        for (size_t i = 0; i < size; ++i) {
            core.feed(wire[i], nowMs);
        }
    };
    std::vector<Event> firstAfterSilence;
    DecisionMemory gear;
    for (uint32_t nowMs = 0; nowMs < 20000U; nowMs += 50U) {
        if (nowMs == 12000U) {
            remoteSilent = true;   // the remote stops sending
        }
        sdv::link::Frame state = vehicle.state(nowMs);
        state.counter = counterVehicle++;
        feed(state, nowMs);
        if (!remoteSilent) {
            sdv::link::Frame demands = sdv::sim::remoteDemands(nowMs);
            demands.counter = counterRemote++;
            feed(demands, nowMs);
        }
        if ((nowMs % 100U) == 0U) {
            sdv::link::Frame drive = vehicle.drive(nowMs);
            drive.counter = counterVehicle++;
            feed(drive, nowMs);
        }
        const Decision decision = decide(region, nowMs, gear);
        region.counters.commandMode.store(static_cast<uint32_t>(decision.mode));
        region.counters.commandsSent.store(region.counters.commandsSent.load() + 1U);
        uint8_t wire[sdv::link::kMaxWireSize];
        const size_t size = encodeCommand(decision.command, commandCounter++, nowMs, wire, sizeof(wire));
        sdv::link::StreamDecoder decoder;
        sdv::link::Frame frame;
        sdv::sim::DriveCommand command;
        for (size_t i = 0; i < size; ++i) {
            if ((decoder.feed(wire[i], frame) == sdv::link::FeedResult::Frame) && sdv::sim::readDriveCommand(frame, command)) {
                vehicle.command(command, nowMs);
            }
        }
        for (uint32_t step = 0; step < 3U; ++step) {   // the auditor looks every 20 ms; three looks per 50 ms is close enough
            for (const Event& ev : look(auditor, region, static_cast<uint64_t>(nowMs) + (step * 17U))) {
                all.push_back(ev);
            }
        }
    }
    bool beforeSilence = true;
    for (const Event& e : all) {
        if (e.hostMs < 12000U) {
            beforeSilence = beforeSilence && ((e.kind == "attached") || (e.kind == "command_mode") || (e.kind == "source_fresh") || (e.kind == "source_stale") || (e.kind == "test_tag"));
        }
    }
    check(beforeSilence && (count(all, "core_stalled") == 0U) && (count(all, "counter_backwards") == 0U), "real core, 12 s of normal running: no stall, no counter going backwards, nothing refused");
    check(has(all, "source_stale", "source=remote") && has(all, "command_mode", "normal -> remote stale"),
          "the remote goes silent: the auditor logs the stale remote and the core's change to `remote stale`");
    check(count(all, "safe_state_missing") == 0U, "the real core reacts in time: the auditor's own check finds no missing safe state");
    size_t flaws = 0U;
    for (const Event& e : all) {
        flaws += isFlaw(e.kind) ? 1U : 0U;
    }
    check(flaws == 0U, "real core, the remote goes silent: no event is a flaw, the core's reaction is the item working");
}

/* The recorder on its own: a trace line every 100 ms, flaws at chosen times. */
void testFlawRecorder()
{
    check(isFlaw("core_stalled") && isFlaw("core_restarted") && isFlaw("safe_state_missing") && isFlaw("safe_state_stuck") && isFlaw("counter_backwards") &&
              isFlaw("command_write_failed"),
          "flaws: the core stalling or restarting, a failed command, a counter backwards and the two safe-state checks");
    check(!isFlaw("refused") && !isFlaw("source_stale") && !isFlaw("command_mode") && !isFlaw("frames_missing") && !isFlaw("sender_restart") && !isFlaw("core_resumed"),
          "not flaws: what the chain does correctly in reaction to a fault, and the core resuming");

    FlawRecorder recorder;
    DumpAction action;
    bool opened = false;
    for (uint64_t t = 0U; t < 9000U; t += 100U) {
        action = DumpAction{};
        recorder.add(t, std::to_string(t) + "\ttrace\tx", false, action);
        opened = opened || action.open;
    }
    check(!opened && !recorder.dumping(), "recorder: 9 s of trace lines and no flaw: no file is asked for");

    action = DumpAction{};
    recorder.add(9000U, "9000\tcore_stalled\tx", true, action);
    check(action.open && action.sync && (action.name == "flaw_0000009000.tsv"), "recorder: a flaw asks for a file named after its time, synced");
    check(!action.lines.empty() && (action.lines.front().rfind("4000\t", 0) == 0) && (action.lines.back() == "9000\tcore_stalled\tx") && (action.lines.size() == 51U),
          "recorder: the file starts with the 5 s before the flaw (50 trace lines from 4000 ms) and ends with the flaw's own line");

    action = DumpAction{};
    recorder.add(9100U, "9100\ttrace\tx", false, action);
    check(!action.open && (action.lines.size() == 1U) && !action.sync, "recorder: a later line goes to the same file, without a sync");
    action = DumpAction{};
    recorder.add(11000U, "11000\tsafe_state_missing\tx", true, action);
    check(!action.open && (action.lines.size() == 1U) && action.sync, "recorder: a second flaw in the same burst goes to the same file and is synced");
    action = DumpAction{};
    recorder.tick(15000U, action);
    check(!action.close, "recorder: 4 s after the last flaw the file is still open");
    recorder.tick(16001U, action);
    check(action.close && !recorder.dumping(), "recorder: after 5 s without a flaw the file is closed");

    action = DumpAction{};
    recorder.add(30000U, "30000\tcore_restarted\tx", true, action);
    check(action.open && (action.name == "flaw_0000030000.tsv") && (action.lines.size() == 1U), "recorder: a flaw after a quiet period starts a new file (here with nothing before it)");

    FlawRecorder flapping;
    size_t opens = 0U;
    size_t closes = 0U;
    for (uint64_t t = 0U; t <= 130000U; t += 4000U) {
        action = DumpAction{};
        flapping.add(t, "x", true, action);
        opens += action.open ? 1U : 0U;
        closes += action.close ? 1U : 0U;
    }
    check((opens == 3U) && (closes == 2U), "recorder: a flaw every 4 s for 130 s does not grow one file without end: a new file at 60 s and 120 s");

    FlawRecorder many;
    size_t files = 0U;
    size_t skipped = 0U;
    for (size_t i = 0U; i < 25U; ++i) {
        action = DumpAction{};
        many.add(i * 100000U, "x", true, action);
        files += action.open ? 1U : 0U;
        skipped += action.skipped ? 1U : 0U;
    }
    check((files == kMaxDumpFiles) && (skipped == 5U), "recorder: after 20 files the rest are reported as skipped and no file is asked for");
}

}  // namespace

int main()
{
    testByHand();
    testCoreRestart();
    testCoreAndSenderRestart();
    testSources();
    testCoreLiveness();
    testIndependentCheck();
    testWithTheRealCore();
    testFlawRecorder();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
