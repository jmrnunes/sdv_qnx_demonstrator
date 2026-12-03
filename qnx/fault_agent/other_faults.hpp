/* The faults in other software of the Pi, beside the safety core (docs/architecture/fault_injection.md; C++17, QNX): a signal to the auditor, the cluster or the
 * Linux guest, and the free memory taken away. Part of the fault agent, so of development builds only. */
#ifndef SDV_FAULT_AGENT_OTHER_FAULTS_HPP
#define SDV_FAULT_AGENT_OTHER_FAULTS_HPP
#include <sys/types.h>

#include <cstdint>

namespace sdv::fault {

/* What tells the Linux guest's qvm from any other (qnx/hypervisor/host/demo.sh starts it with this file). A guest is never acted on by the program's name
 * alone: another guest on the board would be hit too (docs/studies/S14). */
constexpr const char* kGuestMark = "run.qvmconf";

/* Sends `signal` to every process whose program is `program` and, if `argument` is given, that has an argument containing it. False if none was found or the
 * signal could not be sent. */
bool signalProcess(const char* program, const char* argument, int signal) noexcept;

/* A process stopped as if it hung (or, with `stops` false, only watched), looked at again at a given time: has something replaced it? A stopped one that
 * nothing replaced is let go. The strings must outlive the object. */
class Frozen {
public:
    enum class Outcome : std::uint8_t { Pending, Replaced, Left };

    /* `program` and `argument` as for signalProcess(); `what` names it in the agent's record. */
    constexpr Frozen(const char* program, const char* argument, const char* what, bool stops = true) noexcept
        : program_(program), argument_(argument), what_(what), stops_(stops) {}

    bool start(std::uint64_t untilMs) noexcept;   // false if the process was not found
    void poll(std::uint64_t nowMs) noexcept;      // call often; a watched one is judged as soon as it is gone

    /* What to report in place of `code` for a test whose pass is that the process was replaced: nothing while that is open, then the code, with
     * sdv::injection::kBreachBit if it was not. */
    std::uint16_t report(std::uint16_t code) const noexcept;

private:
    const char* program_;
    const char* argument_;
    const char* what_;
    bool stops_;
    Outcome outcome_ = Outcome::Pending;
    pid_t pid_ = 0;   // 0: nothing is frozen
    std::uint64_t untilMs_ = 0U;
};

/* In a thread of its own at the priority of ordinary software: takes memory until only kMemoryLeftMb is free, holds it for `durationMs` and gives it back.
 * False if the thread could not be started. */
bool useUpMemory(std::uint32_t durationMs) noexcept;

}  // namespace sdv::fault
#endif
