/* The auditor, version 1, as a process on the QNX host (qnx/auditor/README.md; C++17).
 *   auditor <log|-> [priority [seconds]]
 *   log       the file the record is appended to, one event per line, or `-` for standard output
 *   priority  SCHED_FIFO priority (QNX 1..255); it should be below the safety core's; without it the process keeps the priority it was started with
 *   seconds   stop after this long (0 or missing: until stopped)
 * Waits for the region the safety core publishes, maps it read-only and looks at it every 20 ms. A line is: host time in ms, a tab, the kind of event, a tab, the detail.
 * A summary line is added every 5 seconds, so that a silent log can be told from a dead auditor. */
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <vector>

#include "auditor.hpp"

namespace {

constexpr long kObservePeriodNs = 20L * 1000L * 1000L;
constexpr uint64_t kSummaryPeriodMs = 5000U;
constexpr uint64_t kAttachRetryMs = 500U;

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

void sleepNs(long nanoseconds) noexcept
{
    timespec pause{};
    pause.tv_nsec = nanoseconds;
    nanosleep(&pause, nullptr);
}

const sdv::core::Region* mapRegion()
{
    const int fd = shm_open(sdv::core::kRegionName, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    void* const mapped = mmap(nullptr, sizeof(sdv::core::Region), PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (mapped == MAP_FAILED) {
        return nullptr;
    }
    const sdv::core::Region* const region = static_cast<const sdv::core::Region*>(mapped);
    if (!sdv::core::looksValid(*region)) {
        munmap(mapped, sizeof(sdv::core::Region));
        return nullptr;
    }
    return region;
}

void write(FILE* log, uint64_t hostMs, const char* kind, const char* detail)
{
    std::fprintf(log, "%llu\t%s\t%s\n", static_cast<unsigned long long>(hostMs), kind, detail);
    std::fflush(log);
}

}  // namespace

int main(int argc, char** argv)
{
    if ((argc < 2) || (argc > 4)) {
        std::fprintf(stderr, "usage: auditor <log|-> [priority [seconds]]\n");
        return 2;
    }
    FILE* const log = (std::strcmp(argv[1], "-") == 0) ? stdout : std::fopen(argv[1], "a");
    if (log == nullptr) {
        std::fprintf(stderr, "auditor: cannot open the log %s (%s)\n", argv[1], std::strerror(errno));
        return 1;
    }
    const int priority = (argc > 2) ? std::atoi(argv[2]) : 0;
    const long seconds = (argc > 3) ? std::atol(argv[3]) : 0;
    if (priority > 0) {
        sched_param param{};
        param.sched_priority = priority;
        if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) != 0) {
            std::fprintf(stderr, "auditor: cannot set priority %d (%s)\n", priority, std::strerror(errno));
            return 1;
        }
    }

    const uint64_t startMs = monotonicMs();
    write(log, startMs, "auditor_started", "waiting for the region");
    const sdv::core::Region* region = nullptr;
    sdv::auditor::Auditor auditor;
    std::vector<sdv::auditor::Event> events;
    uint64_t nextSummaryMs = startMs + kSummaryPeriodMs;
    uint64_t nextAttachMs = startMs;
    for (;;) {
        const uint64_t nowMs = monotonicMs();
        if ((seconds > 0) && (nowMs >= (startMs + (static_cast<uint64_t>(seconds) * 1000U)))) {
            break;
        }
        if (region == nullptr) {
            if (nowMs >= nextAttachMs) {
                region = mapRegion();
                nextAttachMs = nowMs + kAttachRetryMs;
            }
            if (region == nullptr) {
                sleepNs(kObservePeriodNs);
                continue;
            }
        }
        events.clear();
        auditor.observe(*region, nowMs, events);
        for (const sdv::auditor::Event& event : events) {
            write(log, event.hostMs, event.kind.c_str(), event.detail.c_str());
        }
        if (nowMs >= nextSummaryMs) {
            nextSummaryMs = nowMs + kSummaryPeriodMs;
            write(log, nowMs, "summary", auditor.summary(nowMs).c_str());
        }
        sleepNs(kObservePeriodNs);
    }
    write(log, monotonicMs(), "auditor_stopped", "");
    return 0;
}
