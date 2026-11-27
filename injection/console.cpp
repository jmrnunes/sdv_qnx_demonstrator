#include "console.hpp"

#include <cstdio>
#include <cstring>

namespace sdv::injection {

namespace {

constexpr std::size_t kWords = 4U;   // one more than any command has, to notice words that are too many
constexpr std::size_t kWordSize = 16U;

/* Splits a line at spaces. Returns the number of words, at most kWords; a word that is too long is cut, so it matches nothing. */
std::size_t split(const char* line, char (&words)[kWords][kWordSize]) noexcept
{
    std::size_t count = 0U;
    while ((*line != '\0') && (count < kWords)) {
        while (*line == ' ') {
            ++line;
        }
        std::size_t length = 0U;
        bool tooLong = false;
        while ((*line != '\0') && (*line != ' ')) {
            if (length < (kWordSize - 2U)) {
                words[count][length++] = *line;
            } else {
                tooLong = true;
            }
            ++line;
        }
        if (length != 0U) {
            if (tooLong) {
                words[count][length++] = '~';
            }
            words[count][length] = '\0';
            ++count;
        }
    }
    return count;
}

/* A test identifier: digits only, and one that is in the catalogue. */
const Test* testNamed(const char* word) noexcept
{
    std::uint32_t id = 0U;
    for (const char* c = word; *c != '\0'; ++c) {
        if ((*c < '0') || (*c > '9') || (id > 0xFFFFU)) {
            return nullptr;
        }
        id = (id * 10U) + static_cast<std::uint32_t>(*c - '0');
    }
    return (id <= 0xFFFFU) ? findTest(static_cast<std::uint16_t>(id)) : nullptr;
}

Command run(Selection selection) noexcept
{
    return (selection == 0U) ? Command{} : Command{Action::Run, selection};
}

double seconds(std::uint32_t ms) noexcept
{
    return static_cast<double>(ms) / 1000.0;
}

}  // namespace

Command parseCommand(const char* line) noexcept
{
    char words[kWords][kWordSize] = {};
    const std::size_t count = split(line, words);
    if (count == 0U) {
        return Command{Action::Nothing, 0U};
    }
    if ((count < 2U) || (std::strcmp(words[0], "run") != 0)) {
        return Command{};
    }
    if (count == 2U) {
        if (std::strcmp(words[1], "-l") == 0) {
            return Command{Action::List, 0U};
        }
        if (std::strcmp(words[1], "-a") == 0) {
            return run(selectAll());
        }
        return Command{};
    }
    if (count != 3U) {
        return Command{};
    }
    if (std::strcmp(words[1], "-t") == 0) {
        const Test* const test = testNamed(words[2]);
        return (test != nullptr) ? run(selectTest(test->id)) : Command{};
    }
    if (std::strcmp(words[1], "-g") == 0) {
        for (const GroupInfo& info : kGroups) {
            if (std::strcmp(words[2], info.name) == 0) {
                return run(selectGroup(info.group));
            }
        }
    }
    return Command{};
}

void describe(const Event& event, char* out, std::size_t capacity) noexcept
{
    const unsigned id = (event.test != nullptr) ? static_cast<unsigned>(event.test->id) : 0U;
    const char* const name = (event.test != nullptr) ? event.test->name : "";
    const unsigned long affected = static_cast<unsigned long>(event.framesAffected);
    switch (event.kind) {
        case EventKind::Started:
            std::snprintf(out, capacity, "test %u started: %s (%s)", id, name, event.test->detail);
            break;
        case EventKind::Finished:
            if (event.verdict == Verdict::NotRun) {
                std::snprintf(out, capacity, "test %u NOT RUN: %s", id, event.reason);
            } else if (event.verdict == Verdict::Fail) {
                std::snprintf(out, capacity, "test %u FAIL: %s; frames affected %lu", id, event.reason, affected);
            } else if (event.safeStateSeen) {
                std::snprintf(out, capacity, "test %u PASS: safe state after %.2f s, normal again after %.2f s; frames affected %lu", id, seconds(event.safeStateAfterMs),
                              seconds(event.normalAfterMs), affected);
            } else {
                std::snprintf(out, capacity, "test %u PASS: no safe state, as expected; frames affected %lu", id, affected);
            }
            break;
        case EventKind::Done:
            std::snprintf(out, capacity, "done: %u passed, %u failed, %u not run", static_cast<unsigned>(event.passed), static_cast<unsigned>(event.failed),
                          static_cast<unsigned>(event.notRun));
            break;
        case EventKind::Nothing:
            if (capacity != 0U) {
                out[0] = '\0';
            }
            break;
    }
}

}  // namespace sdv::injection
