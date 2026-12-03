/* Native test of the injector's console: the typed commands, the menu, what is shown and the report. Prints PASS or FAIL for each check and exits 1 on any
 * failure. The safety core is imitated here: every 50 ms it passes on what is asked for, and enters its safe state for the tests that expect it. It takes old
 * data and a stuck speed as they come and does not brake for an obstacle, so tests 8, 17 and 18 fail against it. The rules themselves are tested in
 * judge_selftest.cpp, the tests against the real receive checks and control logic in qnx/safety_core/core_selftest.cpp. */
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>

#include "console.hpp"
#include "ideal_commands.hpp"
#include "frame.hpp"

using namespace sdv::injection;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    if (!ok) {
        ++failures;
    }
}

class Text final : public Output {
public:
    void write(const char* text) noexcept override { all += text; }
    std::string all;
};

size_t count(const std::string& text, const std::string& part)
{
    size_t n = 0U;
    for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size())) {
        ++n;
    }
    return n;
}

/* A console on an imitated board and core, with its own clock. */
struct Bench {
    Text text;
    Console console{text};
    Injector injector;
    uint32_t nowMs = 0U;
    bool coreSends = true;
    bool coreReacts = true;
    bool piReports = true;      // the imitated Pi reports its faults in the commands' test tag
    uint32_t reactionMs = 0U;   // since when the imitated core has seen a test that expects its safe state
    const Test* seen = nullptr;   // the test running, and since when
    uint32_t seenMs = 0U;

    Bench() { console.start(nowMs); }

    void pass(uint32_t ms)
    {
        for (const uint32_t end = nowMs + ms; nowMs < end;) {
            nowMs += 10U;
            const Test* const test = findTest(injector.activeTest(nowMs));
            if ((nowMs % 50U) != 0U) {   // a frame of each kind is due, and the core answers, every 50 ms
                console.poll(injector, nowMs);
                continue;
            }
            for (const auto& [unit, type] : {std::pair<uint8_t, uint8_t>{1U, 1U}, {1U, 2U}, {1U, 5U}, {2U, 3U}}) {
                sdv::link::Frame frame;
                frame.unit = unit;
                frame.type = type;
                frame.length = 5U;
                Packet packet;
                static_cast<void>(injector.apply(frame, nowMs, packet));
            }
            if (coreSends) {
                console.command(answer(test), nowMs);
            }
            console.poll(injector, nowMs);
        }
    }

    Observation answer(const Test* test)
    {
        Observation o;
        Inputs inputs;
        if (injector.inputs(nowMs, inputs)) {
            o.brakePct = inputs.demands.brakePct;
            o.throttlePct = (o.brakePct > 0U) ? 0U : inputs.demands.throttlePct;
            o.steeringPct = inputs.demands.steeringPct;
            o.gear = inputs.demands.gear;
            o.hazard = inputs.demands.hazard;
        }
        o.speedMmPerS = kStabilitySpeedMmPerS + 500U;
        o.testTag = (piReports && (test != nullptr) && (test->piFault != PiFault::None)) ? test->id : static_cast<uint16_t>(0U);
        const bool wants = coreReacts && (test != nullptr) && ((test->check == Check::SafeAndBack) || (test->check == Check::StaysSafe));
        reactionMs = wants ? ((reactionMs == 0U) ? nowMs : reactionMs) : 0U;
        o.safeState = wants && ((nowMs - reactionMs) >= 400U);
        if (coreReacts && (test != nullptr)) {
            if (test != seen) {
                seen = test;
                seenMs = nowMs;
            }
            ideal::assist(*test, nowMs - seenMs, o);
        }
        return o;
    }

    /* Types a line and returns what the console wrote in answer. */
    std::string type(const std::string& keys, const char* ending = "\r\n")
    {
        const size_t before = text.all.size();
        for (const char c : keys + ending) {
            console.key(c, nowMs);
        }
        return text.all.substr(before);
    }

    /* What was written during `ms`. */
    std::string during(uint32_t ms)
    {
        const size_t before = text.all.size();
        pass(ms);
        return text.all.substr(before);
    }
};

bool has(const std::string& text, const std::string& part)
{
    return text.find(part) != std::string::npos;
}

void testCommands()
{
    const auto runs = [](const char* line, Selection selection) {
        const Command c = parseCommand(line);
        return (c.action == Action::Run) && (c.selection == selection);
    };
    check((parseCommand("run -l").action == Action::List) && runs("run -a", 0x7FFFFFFFFFFFFFFFULL) && runs("run -t 19", 0x20U) && runs("  run   -g  integrity ", 0x1CU) &&
              runs("run -g counter", 0x60U) && runs("run -g loss", 0xF00U) && runs("run -g pi", 0x7800000000000ULL) && runs("run -g interference", 0x7FF8000000000000ULL) && (parseCommand("").action == Action::Nothing) && (parseCommand("   ").action == Action::Nothing),
          "commands: list, all, one test, each group, and an empty line");
    const Command plain = parseCommand("run -c 7");
    const Command many = parseCommand("run -c 65535 200");
    check((plain.action == Action::Chaos) && (plain.seed == 7U) && (plain.tests == kChaosTests) && (many.action == Action::Chaos) && (many.seed == 65535U) && (many.tests == 200U),
          "commands: a chaos run with its seed, and with a number of tests");
    bool refused = true;
    for (const char* line : {"run", "run -x", "run -t", "run -t 0", "run -t 3", "run -t 65", "run -t 3x", "run -t -1", "run -t 65537", "run -t 3 4", "run -g", "run -g all",
                             "run -g integrityintegrity", "run -a now", "run -l 1", "stop", "RUN -a", "1", "run -c", "run -c 0", "run -c 70000", "run -c 5 0", "run -c 5 201", "run -c 5 3 1", "run -c x"}) {
        refused = refused && (parseCommand(line).action == Action::Invalid);
    }
    check(refused, "commands: anything else is no command");
}

void testMenu()
{
    Bench bench;
    bench.coreSends = false;
    check(bench.during(1490U).empty() && has(bench.during(20U), "FAULT INJECTOR") && has(bench.text.all, "not heard"),
          "start: without the core the menu comes after 1.5 s and says the core is not heard");
    Bench heard;
    check(has(heard.during(60U), "answering") && (count(heard.text.all, "FAULT INJECTOR") == 1U) && heard.during(3000U).empty(),
          "start: the menu comes as soon as the core is heard, once");
    const std::string menu = heard.type("");
    check(has(menu, "1  Run one test") && has(menu, "2  Run a group") && has(menu, "3  Run all tests") && has(menu, "4  Live data") && has(menu, "5  Save report") && has(menu, "6  Chaos run") &&
              (count(menu, "FAULT INJECTOR") == 1U),
          "menu: Enter, sent as CR and LF, shows it once");
    check((count(heard.type("", "\n"), "FAULT INJECTOR") == 1U) && (count(heard.type("", "\r"), "FAULT INJECTOR") == 1U), "menu: CR alone or LF alone end a line too");

    check(has(heard.type("9"), "Type 1 to 6"), "menu: another choice is answered with what can be typed");
    check(has(heard.type("5"), "nothing to report"), "report: with no result there is none");
    const std::string tests = heard.type("1");
    check(has(tests, "Corrupted vehicle data") && has(tests, "Obstacle ahead") && has(tests, "Test number"), "choice 1: the tests, then a number is asked for");
    check(has(heard.type("99"), "No such test") && has(heard.type(""), "Run one test"), "choice 1: an unknown number is refused; Enter goes back to the menu");
    heard.type("2");
    check(has(heard.type("13"), "No such group") && has(heard.type(""), "Run one test"), "choice 2: an unknown group is refused; Enter goes back to the menu");
    check(!heard.console.live() && has(heard.type("4"), "Live data") && heard.console.live() && has(heard.type("anything"), "Run one test") && !heard.console.live(),
          "choice 4: the live view is on until a line is entered");
    check(has(heard.type("run -l"), "Repeated remote data"), "command: run -l lists the tests from the menu");
}

void testTyping()
{
    Bench bench;
    bench.pass(100U);
    check(bench.type("ab\x7f\b\b" "3", "") == "ab\b \b\b \b3", "typing: each character is shown; erasing stops at the start of the line");
    bench.type("", "\x7f");
    check(bench.type("\x1b[A\x1bOB", "").empty(), "typing: arrow keys are ignored");
    const std::string tooLong = bench.type(std::string(60U, 'x'), "");
    check(tooLong == std::string(Console::kLineCapacity - 1U, 'x'), "typing: characters beyond the line's length are not taken");
    check(has(bench.type(""), "Type 1 to 6"), "typing: the over-long line is answered like any unknown one");
}

void testRuns()
{
    Bench bench;
    bench.pass(100U);
    check(has(bench.type("3"), "Waiting for the safety core"), "choice 3: runs all tests");
    check(has(bench.type("1"), "A test is running") && has(bench.type("run -t 2"), "A test is running") && has(bench.type("5"), "A test is running") &&
              bench.type("").find("FAULT INJECTOR") == std::string::npos,
          "while tests run, choices and commands are refused and Enter shows no menu");
    const std::string run = bench.during(680000U);
    check((count(run, "TESTING...") == kTestCount) && (count(run, std::string(colour::kPass) + "PASS") == 58U) && (count(run, std::string(colour::kFail) + "FAIL") == 5U),
          "run: each of the sixty-three shows TESTING and then a green PASS or a red FAIL");
    check(has(run, std::string(colour::kBusy) + "TESTING") && has(run, "safe state after 0.4") && has(run, "no safe state") &&
              has(run, "the core did not brake in time"),
          "run: TESTING is yellow; a result says what was seen, or why it failed");
    check(has(run, std::string(colour::kFail) + "Done: 58 passed, 5 failed, 0 not run") && (run.find("Done:") < run.rfind("FAULT INJECTOR")),
          "run: the counts at the end, red when something failed, then the menu again");

    bench.type("1");
    bench.coreReacts = false;
    bench.type("2");
    const std::string failed = bench.during(9000U);
    check(has(failed, std::string(colour::kFail) + "FAIL") && has(failed, "did not go to its safe state") && has(failed, std::string(colour::kFail) + "Done: 0 passed, 1 failed"),
          "choice 1, test 2, with a core that does not react: a red FAIL and its reason");
    bench.coreSends = false;
    bench.type("2");
    bench.type("counter");
    const std::string silent = bench.during(23000U);
    check(has(silent, std::string(colour::kNotRun) + "NOT RUN") && has(silent, "no command from the core arrives") && has(silent, "not heard"),
          "choice 2, by name, without the core: NOT RUN, and the menu says it is not heard");
    Bench noAgent;
    noAgent.pass(100U);
    noAgent.piReports = false;
    noAgent.type("2");
    noAgent.type("11");
    const std::string unreported = noAgent.during(30000U);
    check((count(unreported, std::string(colour::kNotRun) + "NOT RUN") == 4U) && has(unreported, "is the fault agent running?") &&
              has(unreported, "Done: 0 passed, 0 failed, 4 not run"),
          "choice 2, group 11, without the Pi's report: the four tests inside the Pi are NOT RUN");
    Bench withAgent;
    withAgent.pass(100U);
    withAgent.type("run -t 20");
    check(has(withAgent.during(9000U), "longest time without a command 0.050 s") && has(withAgent.type("5"), "| - | 0.050 s | 0 | yes | - |"),
          "a test inside the Pi with the report: its result gives the longest gap, the report says the Pi reported");

    const std::string report = bench.type("5");
    const size_t begin = report.find(kReportBegin);
    const size_t end = report.find(kReportEnd);
    check((begin != std::string::npos) && (end != std::string::npos) && (begin < end) && (report.find('\x1b') >= begin) &&
              (report.substr(begin, end - begin).find('\x1b') == std::string::npos),
          "report: between its two marker lines, without colour codes");
    check(has(report, "Results since it started: 66 (passed 58, failed 6, not run 2).") &&
              has(report, "| 3 | 1 | integrity | One corrupted frame | FM-005 | no safe state | PASS | - | - | - | 0.050 s | 1 | - | - |") &&
              has(report, "| 64 | 2 | integrity | Corrupted vehicle data | FM-005, FM-009 | safe state, then normal again | FAIL | - | - | - |") &&
              has(report, "| the core did not go to its safe state |") &&
              has(report, "| 66 | 8 | counter | Old frames replayed | FM-007 | throttle stays at the present 20 % | NOT RUN | - | - | - | - | 0 | - | no command from the core arrives |"),
          "report: every result with its test, group, analysis rows, rule, verdict, times, frames and reason");
    check(has(report, "| FM-009 | safe state within 0.55 s, then normal | PASS | 0.4") && has(report, "does not show that a damaged or repeated frame") &&
              has(report, "a test of something not built yet fails"),
          "report: the times of a safe state, and what a result does and does not say");
}

/* The names of the tests of a run, as its TESTING lines give them. */
std::string started(const std::string& text)
{
    std::string names;
    for (size_t at = text.find("TEST "); at != std::string::npos; at = text.find("TEST ", at + 1U)) {
        const size_t end = text.find("TESTING...", at);
        if ((end != std::string::npos) && (end < text.find("\r\n", at))) {
            names += text.substr(at, 7U);
        }
    }
    return names;
}

void testChaos()
{
    const auto run = [](const char* command) {
        Bench bench;
        bench.pass(100U);
        std::string text = bench.type(command);
        text += bench.during(200000U);
        text += bench.type("5");
        return text;
    };
    const std::string first = run("run -c 5 8");
    const std::string again = run("run -c 5 8");
    const std::string other = run("run -c 6 8");
    check(has(first, "Chaos run, seed 5: 8 tests") && (count(first, "TESTING...") == 8U) && has(first, "Done:"), "chaos: as many tests as asked, with the seed shown");
    check((started(first).size() == 56U) && (started(first) == started(again)) && (started(first) != started(other)), "chaos: the same seed, the same tests in the same order; another seed, others");
    check(has(first, "Runs 1 to 8 are a chaos run with seed 5 (run -c 5 <tests>)."), "chaos: the report names the seed");
    Bench menu;
    menu.pass(100U);
    check(has(menu.type("6"), "Seed, 1 to 65535") && has(menu.type("abc"), "No such seed") && has(menu.type("9"), "Chaos run, seed 9: 20 tests") && has(menu.type("6"), "A test is running"),
          "choice 6: asks for the seed and starts the run");
    Bench fresh;
    fresh.pass(100U);
    fresh.type("6");
    check(has(fresh.type("0"), "Chaos run, seed "), "choice 6, seed 0: a new one from the board's clock");
}

void testReportCapacity()
{
    Report report;
    Event event;
    report.add(event);
    check(report.empty(), "report: only finished tests are kept");
    event.kind = EventKind::Finished;
    event.test = &kCatalogue[0];
    event.verdict = Verdict::Pass;
    for (size_t n = 0U; n < (Report::kCapacity + 3U); ++n) {
        report.add(event);
    }
    Text text;
    report.print(text, 125000U);
    check(has(text.all, "running for 125 s. Results since it started: 67 (passed 67") && has(text.all, "The first 3 results are no longer kept") &&
              !has(text.all, "| 3 | 24 |") && has(text.all, "| 4 | 24 |") && has(text.all, "| 67 | 24 |") && (count(text.all, "| baseline |") == Report::kCapacity),
          "report: the newest 64 results are kept, the count of all stays right");
}

}  // namespace

int main()
{
    testCommands();
    testMenu();
    testTyping();
    testRuns();
    testChaos();
    testReportCapacity();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
