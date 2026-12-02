/* Development builds only (SDV_FAULT_INJECTION): makes the auditor run away on request, to show that the limits it is started in hold
 * (docs/architecture/auditor.md). On SIGUSR1 it asks for four threads in busy loops for kRunawayMs, a worse fault than one looping thread; they inherit the
 * auditor's priority, processor lock and user. Locked to one processor, the first loop keeps the others from being created: the load is that processor, whole.
 * C++17, QNX. */
#ifndef SDV_AUDITOR_RUNAWAY_HPP
#define SDV_AUDITOR_RUNAWAY_HPP
#include <cstdint>

namespace sdv::auditor {

constexpr uint64_t kRunawayMs = 16000U;

/* Installs the signal handler. False if it could not. */
bool armRunaway() noexcept;

/* True once for each request received since the last call. */
bool runawayRequested() noexcept;

/* Runs away for kRunawayMs and returns. */
void runAway() noexcept;

}  // namespace sdv::auditor
#endif
