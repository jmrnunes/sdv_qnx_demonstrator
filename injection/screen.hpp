/* What the injector's serial console shows (docs/architecture/fault_injection.md; C++17, no operating system, no heap): the menu, the lists and the lines of
 * a run, coloured with ANSI escape codes, which a terminal turns into colour. This part only writes text; what is typed and what happens is console.hpp.
 * Lines end in "\r\n", as a serial terminal needs. */
#ifndef SDV_INJECTION_SCREEN_HPP
#define SDV_INJECTION_SCREEN_HPP
#include "runner.hpp"

namespace sdv::injection {

/* Where the text goes: the serial port on the board, a string in the tests. */
class Output {
public:
    virtual void write(const char* text) noexcept = 0;

protected:
    ~Output() = default;
};

namespace colour {
constexpr const char* kReset = "\x1b[0m";
constexpr const char* kTitle = "\x1b[1;36m";   // bold cyan
constexpr const char* kPass = "\x1b[1;32m";    // bold green
constexpr const char* kFail = "\x1b[1;31m";    // bold red
constexpr const char* kBusy = "\x1b[1;33m";    // bold yellow: a test is running
constexpr const char* kNotRun = "\x1b[1;35m";  // bold magenta
}  // namespace colour

/* The main menu with its prompt; `coreAnswering` says whether the safety core's commands are arriving at this moment. */
void showMenu(Output& out, bool coreAnswering) noexcept;
/* The tests, under their groups. */
void showTests(Output& out) noexcept;
/* The groups, numbered from 1 in the order of kGroups. */
void showGroups(Output& out) noexcept;
/* The line that says which chaos run has begun, so that it can be repeated. */
void showChaos(Output& out, std::uint32_t seed, std::uint32_t tests) noexcept;
/* One line of its own. */
void showLine(Output& out, const char* text) noexcept;
/* A hint, if there is one, and the prompt that waits for typing. */
void showPrompt(Output& out, const char* hint) noexcept;
/* The line of an event of the runner: a test started (TESTING), a result (PASS, FAIL or NOT RUN) or the counts at the end. */
void showEvent(Output& out, const Event& event) noexcept;

}  // namespace sdv::injection
#endif
