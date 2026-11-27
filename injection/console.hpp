/* The words of the injector's serial console (docs/architecture/fault_injection.md; C++17, no operating system, no heap): what a typed line asks for, and the
 * lines that report a result. The reading and writing of the port is the firmware's; this part is also tested on the laptop. The commands:
 *   run -l            list the tests and the groups
 *   run -t <id>       run one test
 *   run -g <group>    run the tests of one group
 *   run -a            run all tests */
#ifndef SDV_INJECTION_CONSOLE_HPP
#define SDV_INJECTION_CONSOLE_HPP
#include <cstddef>
#include <cstdint>

#include "runner.hpp"

namespace sdv::injection {

enum class Action : std::uint8_t { Nothing, List, Run, Invalid };

struct Command {
    Action action = Action::Invalid;
    Selection selection = 0U;   // for Action::Run: never empty
};

/* What a line without its line ending asks for. An empty line is Nothing. */
Command parseCommand(const char* line) noexcept;

constexpr const char* kUsage = "commands: run -l (list), run -t <test>, run -g <group>, run -a (all)";

constexpr std::size_t kLineSize = 200U;

/* One line of text for an event of the runner, without a line ending, cut to the buffer. */
void describe(const Event& event, char* out, std::size_t capacity) noexcept;

}  // namespace sdv::injection
#endif
