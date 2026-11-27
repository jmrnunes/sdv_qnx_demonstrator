#include "screen.hpp"

#include <cstddef>
#include <cstdio>

namespace sdv::injection {

namespace {

constexpr std::size_t kLineSize = 240U;
constexpr std::size_t kDetailSize = 128U;   // leaves the rest of a line for the test and the result word

double seconds(std::uint32_t ms) noexcept
{
    return static_cast<double>(ms) / 1000.0;
}

/* The result word of a test, padded so that what follows lines up, and its colour. */
struct Word {
    const char* text;
    const char* colour;
};

Word wordOf(Verdict verdict) noexcept
{
    switch (verdict) {
        case Verdict::Pass:
            return {"PASS   ", colour::kPass};
        case Verdict::Fail:
            return {"FAIL   ", colour::kFail};
        case Verdict::NotRun:
            break;
    }
    return {"NOT RUN", colour::kNotRun};
}

/* What stands beside the result word. */
void detailOf(const Event& event, char* out, std::size_t capacity) noexcept
{
    const unsigned long affected = static_cast<unsigned long>(event.framesAffected);
    const char* const frames = (event.framesAffected == 1U) ? "frame" : "frames";
    if (event.verdict == Verdict::NotRun) {
        std::snprintf(out, capacity, "%s", event.reason);
    } else if (event.verdict == Verdict::Fail) {
        std::snprintf(out, capacity, "%s (%lu %s affected)", event.reason, affected, frames);
    } else if (event.safeStateSeen) {
        std::snprintf(out, capacity, "safe state after %.2f s, normal again after %.2f s, %lu %s affected", seconds(event.safeStateAfterMs), seconds(event.normalAfterMs),
                      affected, frames);
    } else {
        std::snprintf(out, capacity, "no safe state, as expected, %lu %s affected", affected, frames);
    }
}

}  // namespace

void showLine(Output& out, const char* text) noexcept
{
    out.write(" ");
    out.write(text);
    out.write("\r\n");
}

void showPrompt(Output& out, const char* hint) noexcept
{
    if (hint != nullptr) {
        showLine(out, hint);
    }
    out.write(" > ");
}

void showMenu(Output& out, bool coreAnswering) noexcept
{
    char line[kLineSize];
    std::snprintf(line, sizeof(line), "\r\n %sFAULT INJECTOR%s                    safety core: %s%s%s\r\n\r\n", colour::kTitle, colour::kReset,
                  coreAnswering ? colour::kPass : colour::kFail, coreAnswering ? "answering" : "not heard", colour::kReset);
    out.write(line);
    showLine(out, "  1  Run one test");
    showLine(out, "  2  Run a group");
    showLine(out, "  3  Run all tests");
    showLine(out, "  4  Live data");
    showLine(out, "  5  Save report");
    showPrompt(out, nullptr);
}

void showTests(Output& out) noexcept
{
    char line[kLineSize];
    out.write("\r\n");
    for (const GroupInfo& group : kGroups) {
        std::snprintf(line, sizeof(line), "%s%s%s (%s)", colour::kTitle, group.name, colour::kReset, group.feature);
        showLine(out, line);
        for (const Test& test : kCatalogue) {
            if (test.group == group.group) {
                std::snprintf(line, sizeof(line), "  %2u  %-24s %s", static_cast<unsigned>(test.id), test.name, test.detail);
                showLine(out, line);
            }
        }
    }
}

void showGroups(Output& out) noexcept
{
    char line[kLineSize];
    out.write("\r\n");
    for (std::size_t k = 0U; k < kGroups.size(); ++k) {
        std::snprintf(line, sizeof(line), "  %u  %-10s %s", static_cast<unsigned>(k + 1U), kGroups[k].name, kGroups[k].feature);
        showLine(out, line);
    }
}

void showEvent(Output& out, const Event& event) noexcept
{
    char line[kLineSize];
    if (event.kind == EventKind::Done) {
        const char* const colourOfRun = (event.failed != 0U) ? colour::kFail : ((event.notRun != 0U) ? colour::kNotRun : colour::kPass);
        std::snprintf(line, sizeof(line), "%sDone: %u passed, %u failed, %u not run%s", colourOfRun, static_cast<unsigned>(event.passed),
                      static_cast<unsigned>(event.failed), static_cast<unsigned>(event.notRun), colour::kReset);
        showLine(out, line);
        return;
    }
    if ((event.kind == EventKind::Nothing) || (event.test == nullptr)) {
        return;
    }
    const unsigned id = static_cast<unsigned>(event.test->id);
    if (event.kind == EventKind::Started) {
        std::snprintf(line, sizeof(line), "TEST %-2u %-24s %sTESTING...%s", id, event.test->name, colour::kBusy, colour::kReset);
        showLine(out, line);
        return;
    }
    char detail[kDetailSize];
    detailOf(event, detail, sizeof(detail));
    const Word word = wordOf(event.verdict);
    std::snprintf(line, sizeof(line), "TEST %-2u %-24s %s%s%s  %s", id, event.test->name, word.colour, word.text, colour::kReset, detail);
    showLine(out, line);
}

}  // namespace sdv::injection
