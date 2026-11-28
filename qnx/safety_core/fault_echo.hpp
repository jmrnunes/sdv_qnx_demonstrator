/* The safety core's one connection to the fault injection's test software, in a development build only (-DSDV_FAULT_INJECTION; C++17, QNX): it reads which
 * fault the fault agent reports (../fault_agent/fault_report.hpp) so that main.cpp can put the number into the test tag of the commands. It reads, one word,
 * from a region it did not make; nothing the core decides depends on it. A production build contains none of this (checked by build.sh). */
#ifndef SDV_CORE_FAULT_ECHO_HPP
#define SDV_CORE_FAULT_ECHO_HPP
#include <cstdint>

#include "fault_report.hpp"

namespace sdv::core {

class FaultEcho {
public:
    static constexpr uint64_t kRetryMs = 500U;   // looks for the agent's region this often until it is there

    /* The code to put into a command written at `nowMs` (the host's monotonic clock), 0 for none. */
    uint16_t code(uint64_t nowMs) noexcept;

private:
    const sdv::fault::FaultReport* report_ = nullptr;
    uint64_t nextAttemptMs_ = 0U;
};

}  // namespace sdv::core
#endif
