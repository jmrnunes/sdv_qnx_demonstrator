/* The core watch, a process on the QNX host (README.md; C++17, QNX): it reads the safety core's region, and ends a core that has stopped commanding without
 * ending, so that the boot script starts a new one. It does nothing else and writes nowhere but its log.
 *   core_watch [priority]     priority: SCHED_FIFO priority; it has to be above the core's, or a core that loops would keep the watch from running
 * It acts on the one process whose number the core wrote into its region, and only if that process is still the safety core: never by name alone
 * (docs/studies/S14). */
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>

#include "vehicle_state.hpp"
#include "watch_logic.hpp"

namespace {

using sdv::core::Region;

constexpr long kPollNs = 10000000L;   // 10 ms
constexpr const char* kCoreProgram = "safety_core";
constexpr size_t kPathSize = 64U;
constexpr size_t kNameSize = 256U;

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

/* The safety core's region, read-only; nullptr until the core has made it. */
const Region* mapRegion() noexcept
{
    const int fd = shm_open(sdv::core::kRegionName, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat status{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &status) == 0) && (status.st_size >= static_cast<off_t>(sizeof(Region)))) {
        mapped = mmap(nullptr, sizeof(Region), PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<const Region*>(mapped);
}

sdv::watch::Heartbeat read(const Region* region) noexcept
{
    sdv::watch::Heartbeat seen;
    if ((region == nullptr) || !sdv::core::looksValid(*region)) {
        return seen;
    }
    seen.readable = true;
    seen.pid = region->counters.pid.load(std::memory_order_acquire);
    seen.beats = region->counters.commandsSent.load(std::memory_order_relaxed) + region->counters.commandWriteFailures.load(std::memory_order_relaxed);
    return seen;
}

/* Is this process still the safety core? A number can be given to another process once its own has ended. */
bool isCore(pid_t pid) noexcept
{
    char path[kPathSize];
    std::snprintf(path, sizeof(path), "/proc/%d/cmdline", static_cast<int>(pid));
    const int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return false;
    }
    char name[kNameSize] = {};
    const ssize_t got = ::read(fd, name, sizeof(name) - 1U);
    close(fd);
    if (got <= 0) {
        return false;
    }
    const char* const slash = std::strrchr(name, '/');
    return std::strcmp((slash != nullptr) ? (slash + 1) : name, kCoreProgram) == 0;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc > 2) {
        std::fprintf(stderr, "usage: core_watch [priority]\n");
        return 2;
    }
    const int priority = (argc > 1) ? std::atoi(argv[1]) : 0;
    if (priority > 0) {
        sched_param param{};
        param.sched_priority = priority;
        if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) != 0) {
            std::fprintf(stderr, "core_watch: cannot set priority %d (%s)\n", priority, std::strerror(errno));
            return 1;
        }
    }
    sdv::watch::CoreWatch watch;
    const Region* region = nullptr;
    for (;;) {
        if (region == nullptr) {
            region = mapRegion();
        }
        const uint64_t nowMs = monotonicMs();
        const pid_t pid = static_cast<pid_t>(watch.poll(read(region), nowMs));
        if ((pid > 0) && isCore(pid)) {
            const bool ended = kill(pid, SIGKILL) == 0;
            std::printf("core_watch: %llu ms: the safety core (process %d) stopped commanding: %s\n", static_cast<unsigned long long>(nowMs), static_cast<int>(pid),
                        ended ? "ended" : std::strerror(errno));
            std::fflush(stdout);
        }
        const timespec pause{0, kPollNs};
        nanosleep(&pause, nullptr);
    }
}
