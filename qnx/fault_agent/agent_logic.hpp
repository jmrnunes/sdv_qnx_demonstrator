/* What the fault agent decides (docs/architecture/fault_injection.md; C++17, no operating system calls, so the laptop test uses it too): from the test code it
 * reads, when to carry out which fault, for how long, and what to report. A fault is started once for each appearance of its code: the code has to have been
 * away for kRearmMs before it counts as new, because after the core is killed the same code is read again from the restarted core. */
#ifndef SDV_FAULT_AGENT_AGENT_LOGIC_HPP
#define SDV_FAULT_AGENT_AGENT_LOGIC_HPP
#include <cstdint>

#include "catalogue.hpp"

namespace sdv::fault {

class AgentLogic {
public:
    static constexpr uint64_t kRearmMs = 4000U;
    /* How long the report goes on after the fault, so that a core that could not report during it still does: long after a kill, for the restart. */
    static constexpr uint64_t kTailMs = 1000U;
    static constexpr uint64_t kKillTailMs = 5000U;

    struct Step {
        sdv::injection::PiFault start = sdv::injection::PiFault::None;   // a fault to start now
        uint32_t durationMs = 0U;                                        // for how long, if it lasts
        uint16_t report = 0U;                                            // the code to note now, 0 for none
    };

    /* Call every millisecond or so with the test code in force (0 for none). */
    Step poll(uint16_t testCode, uint64_t nowMs) noexcept;

    /* The fault just started could not be carried out (its target was not there): nothing is reported for it. */
    void abandon() noexcept { reportUntilMs_ = 0U; }

private:
    uint16_t code_ = 0U;         // the Pi fault started last
    uint64_t seenMs_ = 0U;       // when its code was read last
    uint64_t reportUntilMs_ = 0U;
};

}  // namespace sdv::fault
#endif
