/* Native test of the injector's console: the typed commands, the menu, what is shown and the report. Prints PASS or FAIL for each check and exits 1 on any
 * failure. The safety core is imitated here (it answers every 50 ms and enters its safe state for the tests that expect it); the tests against the real
 * receive checks and control logic are in qnx/safety_core/core_selftest.cpp. */
#include <cstdint>
#include <iostream>
#include <string>

#include "console.hpp"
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
    uint32_t reactionMs = 0U;   // since when the imitated core has seen a test that expects its safe state

    Bench() { console.start(nowMs); }

    void pass(uint32_t ms)
    {
        for (const uint32_t end = nowMs + ms; nowMs < end;) {
            nowMs += 10U;
            const Test* const test = findTest(injector.activeTest(nowMs));
            const bool period = (nowMs % 50U) == 0U;   // a frame is due, and the core answers
            if (period && (test != nullptr)) {
                sdv::link::Frame frame;
                frame.unit = static_cast<uint8_t>(test->target);
                Packet packet;
                static_cast<void>(injector.apply(frame, nowMs, packet));
            }
            if (period && coreSends) {
                const bool wants = coreReacts && (test != nullptr) && test->expectsSafeState;
                reactionMs = wants ? ((reactionMs == 0U) ? nowMs : reactionMs) : 0U;
                console.command(wants && ((nowMs - reactionMs) >= 500U), nowMs);
            }
            console.poll(injector, nowMs);
        }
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
    check((parseCommand("run -l").action == Action::List) && runs("run -a", 0x1FU) && runs("run -t 3", 0x04U) && runs("  run   -g  integrity ", 0x03U) &&
              runs("run -g counter", 0x04U) && runs("run -g loss", 0x18U) && (parseCommand("").action == Action::Nothing) && (parseCommand("   ").action == Action::Nothing),
          "commands: list, all, one test, each group, and an empty line");
    bool refused = true;
    for (const char* line : {"run", "run -x", "run -t", "run -t 0", "run -t 6", "run -t 3x", "run -t -1", "run -t 65537", "run -t 3 4", "run -g", "run -g all",
                             "run -g integrityintegrity", "run -a now", "run -l 1", "stop", "RUN -a", "1"}) {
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
    check(has(menu, "1  Run one test") && has(menu, "2  Run a group") && has(menu, "3  Run all tests") && has(menu, "4  Live data") && has(menu, "5  Save report") &&
              (count(menu, "FAULT INJECTOR") == 1U),
          "menu: Enter, sent as CR and LF, shows it once");
    check((count(heard.type("", "\n"), "FAULT INJECTOR") == 1U) && (count(heard.type("", "\r"), "FAULT INJECTOR") == 1U), "menu: CR alone or LF alone end a line too");

    check(has(heard.type("9"), "Type 1 to 5"), "menu: another choice is answered with what can be typed");
    check(has(heard.type("5"), "nothing to report"), "report: with no result there is none");
    const std::string tests = heard.type("1");
    check(has(tests, "Corrupted vehicle data") && has(tests, "Remote silent") && has(tests, "Test number"), "choice 1: the tests, then a number is asked for");
    check(has(heard.type("7"), "No such test") && has(heard.type(""), "Run one test"), "choice 1: an unknown number is refused; Enter goes back to the menu");
    heard.type("2");
    check(has(heard.type("4"), "No such group") && has(heard.type(""), "Run one test"), "choice 2: an unknown group is refused; Enter goes back to the menu");
    check(!heard.console.live() && has(heard.type("4"), "Live data") && heard.console.live() && has(heard.type("anything"), "Run one test") && !heard.console.live(),
          "choice 4: the live view is on until a line is entered");
    check(has(heard.type("run -l"), "Repeated vehicle data"), "command: run -l lists the tests from the menu");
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
    check(has(bench.type(""), "Type 1 to 5"), "typing: the over-long line is answered like any unknown one");
}

void testRuns()
{
    Bench bench;
    bench.pass(100U);
    check(has(bench.type("3"), "Waiting for the safety core"), "choice 3: runs all tests");
    check(has(bench.type("1"), "A test is running") && has(bench.type("run -t 2"), "A test is running") && has(bench.type("5"), "A test is running") &&
              bench.type("").find("FAULT INJECTOR") == std::string::npos,
          "while tests run, choices and commands are refused and Enter shows no menu");
    const std::string run = bench.during(40000U);
    check((count(run, "TESTING...") == 5U) && (count(run, std::string(colour::kPass) + "PASS") == 5U) && (count(run, "FAIL") == 0U),
          "run: each of the five shows TESTING and then a green PASS");
    check(has(run, std::string(colour::kBusy) + "TESTING") && has(run, "safe state after 0.5") && has(run, "no safe state, as expected, 1 frame affected"),
          "run: TESTING is yellow; a result says what was seen");
    check(has(run, std::string(colour::kPass) + "Done: 5 passed, 0 failed, 0 not run") && (run.find("Done:") < run.rfind("FAULT INJECTOR")),
          "run: the counts at the end, in green, then the menu again");

    bench.type("1");
    bench.coreReacts = false;
    bench.type("2");
    const std::string failed = bench.during(9000U);
    check(has(failed, std::string(colour::kFail) + "FAIL") && has(failed, "did not go to its safe state") && has(failed, std::string(colour::kFail) + "Done: 0 passed, 1 failed"),
          "choice 1, test 2, with a core that does not react: a red FAIL and its reason");
    bench.coreSends = false;
    bench.type("2");
    bench.type("counter");
    const std::string silent = bench.during(13000U);
    check(has(silent, std::string(colour::kNotRun) + "NOT RUN") && has(silent, "no command from the core arrives") && has(silent, "not heard"),
          "choice 2, by name, without the core: NOT RUN, and the menu says it is not heard");

    const std::string report = bench.type("5");
    const size_t begin = report.find(kReportBegin);
    const size_t end = report.find(kReportEnd);
    check((begin != std::string::npos) && (end != std::string::npos) && (begin < end) && (report.find('\x1b') >= begin) &&
              (report.substr(begin, end - begin).find('\x1b') == std::string::npos),
          "report: between its two marker lines, without colour codes");
    check(has(report, "Results since it started: 7 (passed 5, failed 1, not run 1).") &&
              has(report, "| 1 | 1 | integrity | One corrupted frame | FM-005 | PASS | - | - | 1 | - |") &&
              has(report, "| 6 | 2 | integrity | Corrupted vehicle data | FM-005, FM-009 | FAIL | - | - | 59 | the core did not go to its safe state |") &&
              has(report, "| 7 | 3 | counter | Repeated vehicle data | FM-006, FM-009 | NOT RUN | - | - | 0 | no command from the core arrives |"),
          "report: every result with its test, group, analysis rows, verdict, times, frames and reason");
    check(has(report, "| 4 | 4 | loss | Vehicle silent | FM-009 | PASS | 0.5") && has(report, "does not show that a damaged or repeated frame"),
          "report: the times of a safe state, and the limit of what a result says");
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
    check(has(text.all, "running for 125 s. Results since it started: 43 (passed 43") && has(text.all, "The first 3 results are no longer kept") &&
              !has(text.all, "| 3 | 1 |") && has(text.all, "| 4 | 1 |") && has(text.all, "| 43 | 1 |") && (count(text.all, "| integrity |") == Report::kCapacity),
          "report: the newest 40 results are kept, the count of all stays right");
}

}  // namespace

int main()
{
    testCommands();
    testMenu();
    testTyping();
    testRuns();
    testReportCapacity();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
