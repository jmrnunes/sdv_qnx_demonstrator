#include "console.hpp"

#include <cstring>

namespace sdv::injection {

namespace {

constexpr std::size_t kWords = 5U;   // one more than any command has, to notice words that are too many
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

/* The number a word of digits stands for; 0 for anything else and for numbers above 0xFFFF. */
std::uint32_t numberOf(const char* word) noexcept
{
    std::uint32_t number = 0U;
    for (const char* c = word; *c != '\0'; ++c) {
        if ((*c < '0') || (*c > '9')) {
            return 0U;
        }
        number = (number * 10U) + static_cast<std::uint32_t>(*c - '0');
        if (number > 0xFFFFU) {
            return 0U;
        }
    }
    return number;
}

/* A test identifier: digits only, and one that is in the catalogue. */
const Test* testNamed(const char* word) noexcept
{
    return findTest(static_cast<std::uint16_t>(numberOf(word)));
}

Command run(Selection selection) noexcept
{
    return (selection == 0U) ? Command{} : Command{Action::Run, selection};
}

/* "run -c <seed>" and "run -c <seed> <tests>". */
Command chaosRun(const char* seedWord, const char* testsWord) noexcept
{
    const std::uint32_t seed = numberOf(seedWord);
    const std::uint32_t tests = (testsWord != nullptr) ? numberOf(testsWord) : kChaosTests;
    if ((seed == 0U) || (tests == 0U) || (tests > Runner::kChaosMost)) {
        return Command{};
    }
    return Command{Action::Chaos, 0U, static_cast<std::uint16_t>(seed), static_cast<std::uint8_t>(tests)};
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
    if (((count == 3U) || (count == 4U)) && (std::strcmp(words[1], "-c") == 0)) {
        return chaosRun(words[2], (count == 4U) ? words[3] : nullptr);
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

void Console::start(std::uint32_t nowMs) noexcept
{
    startedMs_ = nowMs;
    menuDue_ = true;
}

bool Console::coreAnswering(std::uint32_t nowMs) const noexcept
{
    return haveCommand_ && ((nowMs - lastCommandMs_) <= Runner::kCommandGapMs);
}

void Console::menu(std::uint32_t nowMs) noexcept
{
    place_ = Place::Menu;
    menuDue_ = false;
    showMenu(out_, coreAnswering(nowMs));
}

void Console::key(char c, std::uint32_t nowMs) noexcept
{
    // an arrow or function key arrives as ESC, '[' or 'O', and characters up to one of '@' to '~'
    if (escape_ == Escape::Started) {
        escape_ = ((c == '[') || (c == 'O')) ? Escape::Sequence : Escape::None;
        return;
    }
    if (escape_ == Escape::Sequence) {
        if ((c >= '@') && (c <= '~')) {
            escape_ = Escape::None;
        }
        return;
    }
    if (c == '\x1b') {
        escape_ = Escape::Started;
        return;
    }
    const bool secondOfPair = (c == '\n') && afterReturn_;
    afterReturn_ = (c == '\r');
    if (secondOfPair) {
        return;
    }
    if ((c == '\r') || (c == '\n')) {
        out_.write("\r\n");
        typed_[length_] = '\0';
        length_ = 0U;
        entered(typed_.data(), nowMs);
    } else if ((c == '\b') || (c == '\x7f')) {
        if (length_ != 0U) {
            --length_;
            out_.write("\b \b");
        }
    } else if ((c >= ' ') && (c <= '~') && (length_ < (kLineCapacity - 1U))) {
        typed_[length_++] = c;
        const char shown[2] = {c, '\0'};
        out_.write(shown);
    }
}

void Console::entered(const char* line, std::uint32_t nowMs) noexcept
{
    if (place_ == Place::Live) {
        menu(nowMs);
        return;
    }
    const Command command = parseCommand(line);
    switch (command.action) {
        case Action::Run:
            run(command.selection, nowMs);
            break;
        case Action::Chaos:
            chaos(command.seed, command.tests, nowMs);
            break;
        case Action::List:
            showTests(out_);
            showPrompt(out_, nullptr);
            break;
        case Action::Nothing:
            if (!runner_.busy()) {
                menu(nowMs);
            }
            break;
        case Action::Invalid:
            chosen(line, nowMs);
            break;
    }
}

void Console::chosen(const char* line, std::uint32_t nowMs) noexcept
{
    if (runner_.busy()) {
        showLine(out_, "A test is running: wait until it is done.");
        return;
    }
    switch (place_) {
        case Place::Menu:
            if (std::strcmp(line, "1") == 0) {
                place_ = Place::PickTest;
                showTests(out_);
                showPrompt(out_, "Test number, or Enter for the menu");
            } else if (std::strcmp(line, "2") == 0) {
                place_ = Place::PickGroup;
                showGroups(out_);
                showPrompt(out_, "Group number or name, or Enter for the menu");
            } else if (std::strcmp(line, "3") == 0) {
                run(selectAll(), nowMs);
            } else if (std::strcmp(line, "4") == 0) {
                place_ = Place::Live;
                showLine(out_, "Live data, a line every 2 s. Press Enter for the menu.");
            } else if (std::strcmp(line, "5") == 0) {
                if (report_.empty()) {
                    showPrompt(out_, "No test has run yet: there is nothing to report.");
                } else {
                    report_.print(out_, nowMs);
                    showPrompt(out_, "The console program (injector_console.py) saves this report to a file.");
                }
            } else if (std::strcmp(line, "6") == 0) {
                place_ = Place::PickSeed;
                showPrompt(out_, "Seed, 1 to 65535 (0 for a new one), or Enter for the menu");
            } else {
                showPrompt(out_, "Type 1 to 6, or: run -l, run -t <test>, run -g <group>, run -a, run -c <seed>. Enter shows the menu.");
            }
            break;
        case Place::PickTest: {
            const Test* const test = testNamed(line);
            if (test != nullptr) {
                run(selectTest(test->id), nowMs);
            } else {
                showPrompt(out_, "No such test. Test number, or Enter for the menu");
            }
            break;
        }
        case Place::PickGroup: {
            const std::uint32_t number = numberOf(line);   // as listed, from 1
            for (std::size_t k = 0U; k < kGroups.size(); ++k) {
                if ((number == (k + 1U)) || (std::strcmp(line, kGroups[k].name) == 0)) {
                    run(selectGroup(kGroups[k].group), nowMs);
                    return;
                }
            }
            showPrompt(out_, "No such group. Group number or name, or Enter for the menu");
            break;
        }
        case Place::PickSeed: {
            const std::uint32_t number = numberOf(line);
            if (std::strcmp(line, "0") == 0) {
                chaos(static_cast<std::uint16_t>((nowMs % 0xFFFFU) + 1U), kChaosTests, nowMs);   // from the board's clock
            } else if (number != 0U) {
                chaos(static_cast<std::uint16_t>(number), kChaosTests, nowMs);
            } else {
                showPrompt(out_, "No such seed. Seed, 1 to 65535 (0 for a new one), or Enter for the menu");
            }
            break;
        }
        case Place::Live:
            break;
    }
}

void Console::run(Selection selection, std::uint32_t nowMs) noexcept
{
    if (!runner_.begin(selection, nowMs)) {
        showLine(out_, "A test is running: wait until it is done.");
        return;
    }
    running();
}

void Console::chaos(std::uint16_t seed, std::uint8_t tests, std::uint32_t nowMs) noexcept
{
    if (!runner_.beginChaos(seed, tests, nowMs)) {
        showLine(out_, "A test is running: wait until it is done.");
        return;
    }
    showChaos(out_, seed, tests);
    running();
}

void Console::running() noexcept
{
    place_ = Place::Menu;
    menuDue_ = false;
    showLine(out_, "Waiting for the safety core to be in normal mode...");
}

void Console::command(const Observation& command, std::uint32_t nowMs) noexcept
{
    haveCommand_ = true;
    lastCommandMs_ = nowMs;
    runner_.command(command, nowMs);
}

void Console::poll(Injector& injector, std::uint32_t nowMs) noexcept
{
    if (menuDue_ && (coreAnswering(nowMs) || ((nowMs - startedMs_) >= kStartDelayMs))) {
        menu(nowMs);
    }
    const Event event = runner_.poll(injector, nowMs);
    if (event.kind == EventKind::Nothing) {
        return;
    }
    report_.add(event);
    showEvent(out_, event);
    if (event.kind == EventKind::Done) {
        menu(nowMs);
    }
}

}  // namespace sdv::injection
