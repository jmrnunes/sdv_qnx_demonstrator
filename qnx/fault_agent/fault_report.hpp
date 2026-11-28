/* How the fault agent says which fault it is carrying out (docs/architecture/fault_injection.md; C++17, no operating system calls): one word in a small shared
 * region of its own, /sdv_fault_report. The agent is its only writer; a development build of the safety core reads it and puts the number into the test tag of
 * its commands, which is how the injector board learns that the fault was carried out. The word holds the test code in its upper 16 bits and the time of the
 * note (the host's monotonic clock, milliseconds) in the lower 48, so it is read and written in one piece. A note older than kReportMaxAgeMs counts for
 * nothing. Development builds only. */
#ifndef SDV_FAULT_AGENT_FAULT_REPORT_HPP
#define SDV_FAULT_AGENT_FAULT_REPORT_HPP
#include <atomic>
#include <cstdint>

namespace sdv::fault {

constexpr const char* kReportName = "/sdv_fault_report";   // under /dev/shmem on QNX
constexpr uint32_t kReportMagic = 0x54465653U;              // "SVFT" in little-endian bytes
constexpr uint64_t kReportMaxAgeMs = 500U;

constexpr unsigned kCodeShift = 48U;
constexpr uint64_t kTimeMask = (static_cast<uint64_t>(1U) << kCodeShift) - 1U;

struct FaultReport {
    std::atomic<uint32_t> magic{0U};   // written when the region is ready
    uint32_t unused = 0U;
    std::atomic<uint64_t> word{0U};
};

inline void note(FaultReport& report, uint16_t code, uint64_t nowMs) noexcept
{
    report.word.store((static_cast<uint64_t>(code) << kCodeShift) | (nowMs & kTimeMask), std::memory_order_release);
}

/* The code of a recent note, 0 if there is none. */
inline uint16_t noted(const FaultReport& report, uint64_t nowMs) noexcept
{
    if (report.magic.load(std::memory_order_acquire) != kReportMagic) {
        return 0U;
    }
    const uint64_t word = report.word.load(std::memory_order_acquire);
    const uint64_t atMs = word & kTimeMask;
    return ((nowMs >= atMs) && ((nowMs - atMs) <= kReportMaxAgeMs)) ? static_cast<uint16_t>(word >> kCodeShift) : static_cast<uint16_t>(0U);
}

}  // namespace sdv::fault
#endif
