/* The injector's serial console (docs/architecture/fault_injection.md; C++17, no operating system, no heap): takes the characters typed, walks through the
 * menu, runs the tests and keeps their results for the report. Reading the port, the radio and the clock are the firmware's, so all of this is also tested
 * on the laptop (console_selftest.cpp).
 *
 * The menu: 1 one test, 2 a group, 3 all tests, 4 live data, 5 save report, 6 chaos run; an empty line shows it again. These commands work in any place of the menu:
 *   run -l            list the tests and the groups
 *   run -t <id>       run one test
 *   run -g <group>    run the tests of one group
 *   run -a            run all tests
 *   run -c <seed> [n] a chaos run: n tests (kChaosTests if not given) picked from the seed, 1 to 65535 */
#ifndef SDV_INJECTION_CONSOLE_HPP
#define SDV_INJECTION_CONSOLE_HPP
#include <array>
#include <cstddef>
#include <cstdint>

#include "injector.hpp"
#include "report.hpp"
#include "runner.hpp"
#include "screen.hpp"

namespace sdv::injection {

enum class Action : std::uint8_t { Nothing, List, Run, Chaos, Invalid };

constexpr std::uint8_t kChaosTests = 20U;

struct Command {
    Action action = Action::Invalid;
    Selection selection = 0U;   // for Action::Run: never empty
    std::uint16_t seed = 0U;    // for Action::Chaos: never 0
    std::uint8_t tests = 0U;    // for Action::Chaos: 1 to Runner::kChaosMost
};

/* What a typed command (not a menu choice) asks for, from a line without its line ending. An empty line is Nothing. */
Command parseCommand(const char* line) noexcept;

class Console {
public:
    static constexpr std::uint32_t kStartDelayMs = 1500U;   // the first menu waits this long for the core to be heard
    static constexpr std::size_t kLineCapacity = 40U;       // a typed line, with its end: characters beyond it are not taken

    explicit Console(Output& out) noexcept : out_(out) {}

    /* Call once. The first menu follows from poll(), as soon as the core is heard or after kStartDelayMs. */
    void start(std::uint32_t nowMs) noexcept;

    /* A character that arrived on the port. It is shown as typed; a line ends with CR, LF or both. */
    void key(char c, std::uint32_t nowMs) noexcept;

    /* A drive command of the safety core arrived. */
    void command(const Observation& command, std::uint32_t nowMs) noexcept;

    /* Call often: starts and judges the tests in `injector` and shows what happens. */
    void poll(Injector& injector, std::uint32_t nowMs) noexcept;

    /* True while the live data view is open: the firmware prints its status lines then. */
    bool live() const noexcept { return place_ == Place::Live; }

private:
    enum class Place : std::uint8_t { Menu, PickTest, PickGroup, PickSeed, Live };
    enum class Escape : std::uint8_t { None, Started, Sequence };   // inside a key such as an arrow, which is ignored

    bool coreAnswering(std::uint32_t nowMs) const noexcept;
    void menu(std::uint32_t nowMs) noexcept;
    void entered(const char* line, std::uint32_t nowMs) noexcept;
    void chosen(const char* line, std::uint32_t nowMs) noexcept;   // a line that is no command: a choice at the present place
    void run(Selection selection, std::uint32_t nowMs) noexcept;
    void chaos(std::uint16_t seed, std::uint8_t tests, std::uint32_t nowMs) noexcept;
    void running() noexcept;   // a run has begun

    Output& out_;
    Runner runner_;
    Report report_;
    Place place_ = Place::Menu;

    std::array<char, kLineCapacity> typed_{};
    std::size_t length_ = 0U;
    bool afterReturn_ = false;
    Escape escape_ = Escape::None;

    bool menuDue_ = false;
    std::uint32_t startedMs_ = 0U;
    bool haveCommand_ = false;
    std::uint32_t lastCommandMs_ = 0U;
};

}  // namespace sdv::injection
#endif
