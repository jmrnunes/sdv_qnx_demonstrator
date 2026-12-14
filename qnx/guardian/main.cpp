/* The partition guardian, a process on the QNX host (README.md; docs/architecture/partition_guardian.md; C++17, QNX): it keeps the Linux guest inside two limits,
 * that it goes on producing frames and that its virtual machine stays within its processor budget, and restarts it, or after too many restarts switches it off,
 * when it does not. It acts on nothing else.
 *   guardian [priority]     priority: SCHED_FIFO priority; below the safety core's
 * The guest's machine is the qvm started with the file kGuestMark (host/demo.sh): never found by the program's name alone, and checked again just before it is
 * ended (docs/studies/S14). Switched off means the file kOffFile exists, which the supervisor in demo.sh respects. Runs as root, which ending the machine and
 * reading its processor time need. Each action is also told at once, by QNX message passing, to whoever subscribed to its notices (guardian_notice.hpp: the
 * auditor); the shared region is written as before. */
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <new>

#include "guardian_logic.hpp"
#include "guardian_state.hpp"
#include "mapped_region.hpp"
#include "notice_server.hpp"
#include "shm_frame.h"

namespace {

using sdv::guardian::Action;
using sdv::guardian::Reason;

constexpr const char* kGuestProgram = "qvm";
constexpr const char* kGuestMark = "run.qvmconf";
constexpr const char* kFrameRegion = "QVMSHM-lxfb";
constexpr const char* kOffFile = "/tmp/guest.off";
constexpr long kPollNs = 250000000L;
constexpr std::size_t kPathSize = 64U;
constexpr std::size_t kCommandLineSize = 512U;

uint64_t toMs(const timespec& t) noexcept
{
    return (static_cast<uint64_t>(t.tv_sec) * 1000U) + (static_cast<uint64_t>(t.tv_nsec) / 1000000U);
}

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return toMs(now);
}

/* Is this process the Linux guest's machine: the program, with an argument that names the guest's file? */
bool isGuest(pid_t pid) noexcept
{
    char path[kPathSize];
    std::snprintf(path, sizeof(path), "/proc/%d/cmdline", static_cast<int>(pid));
    const int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return false;
    }
    std::array<char, kCommandLineSize> line{};
    const ssize_t got = read(fd, line.data(), line.size() - 1U);
    close(fd);
    if (got <= 0) {
        return false;
    }
    const char* const slash = std::strrchr(line.data(), '/');
    if (std::strcmp((slash != nullptr) ? (slash + 1) : line.data(), kGuestProgram) != 0) {
        return false;
    }
    const std::size_t size = static_cast<std::size_t>(got);
    for (std::size_t at = std::strlen(line.data()) + 1U; at < size; at += std::strlen(line.data() + at) + 1U) {
        if (std::strstr(line.data() + at, kGuestMark) != nullptr) {
            return true;
        }
    }
    return false;
}

pid_t findGuest(pid_t last) noexcept
{
    if ((last != 0) && isGuest(last)) {
        return last;
    }
    DIR* const processes = opendir("/proc");
    if (processes == nullptr) {
        return 0;
    }
    pid_t found = 0;
    for (const dirent* entry = readdir(processes); (entry != nullptr) && (found == 0); entry = readdir(processes)) {
        const pid_t pid = static_cast<pid_t>(std::atol(entry->d_name));
        if ((pid > 0) && isGuest(pid)) {
            found = pid;
        }
    }
    closedir(processes);
    return found;
}

sdv::guardian::Guest look(pid_t pid) noexcept
{
    sdv::guardian::Guest guest;
    if (pid == 0) {
        return guest;
    }
    guest.pid = static_cast<uint32_t>(pid);
    sdv::host::MappedRegion region;   // mapped anew every time: a restarted guest makes a new object under the same name
    if (region.map(kFrameRegion, sizeof(shm_frame_hdr), false, true)) {   // uncached: the guest writes through a device mapping
        const shm_frame_hdr* const header = region.at<shm_frame_hdr>(0U);
        if ((header->magic == SHM_FRAME_MAGIC) && (header->latest != 0U)) {
            guest.haveFrame = true;
            guest.frame = header->latest;
        }
    }
    clockid_t clock{};
    timespec used{};
    if ((clock_getcpuclockid(pid, &clock) == 0) && (clock_gettime(clock, &used) == 0)) {
        guest.haveCpu = true;
        guest.cpuMs = toMs(used);
    }
    return guest;
}

sdv::guardian::State* createState() noexcept
{
    const int fd = shm_open(sdv::guardian::kStateName, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return nullptr;
    }
    void* mapped = MAP_FAILED;
    if (ftruncate(fd, static_cast<off_t>(sizeof(sdv::guardian::State))) == 0) {
        mapped = mmap(nullptr, sizeof(sdv::guardian::State), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    }
    close(fd);
    if (mapped == MAP_FAILED) {
        return nullptr;
    }
    auto* const state = new (mapped) sdv::guardian::State();
    state->magic.store(sdv::guardian::kStateMagic, std::memory_order_release);
    return state;
}

const char* nameOf(Reason reason) noexcept
{
    switch (reason) {
        case Reason::NoFirstFrame:
            return "no first frame";
        case Reason::FramesStopped:
            return "the frames stopped";
        case Reason::OverBudget:
            return "over its processor budget";
        case Reason::None:
            break;
    }
    return "-";
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc > 2) {
        std::fprintf(stderr, "usage: guardian [priority]\n");
        return 2;
    }
    const int priority = (argc > 1) ? std::atoi(argv[1]) : 0;
    if (priority > 0) {
        sched_param param{};
        param.sched_priority = priority;
        if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) != 0) {
            std::fprintf(stderr, "guardian: cannot set priority %d (%s)\n", priority, std::strerror(errno));
            return 1;
        }
    }
    sdv::guardian::State* const state = createState();
    if (state == nullptr) {
        std::fprintf(stderr, "guardian: cannot make the region %s (%s)\n", sdv::guardian::kStateName, std::strerror(errno));
        return 1;
    }
    sdv::guardian::NoticeServer notices;
    if (!notices.start()) {
        std::fprintf(stderr, "guardian: no notices, the name %s cannot be attached (%s); the region is written as usual\n", sdv::guardian::kNoticeName, std::strerror(errno));
    }
    sdv::guardian::Guardian guardian;
    pid_t pid = 0;
    for (;;) {
        pid = findGuest(pid);
        const uint64_t nowMs = monotonicMs();
        const sdv::guardian::Decision decision = guardian.poll(look(pid), nowMs);
        if (decision.action != Action::None) {
            const bool off = decision.action == Action::SwitchOff;
            if (off) {
                const int fd = open(kOffFile, O_WRONLY | O_CREAT, 0644);
                if (fd >= 0) {
                    close(fd);
                }
            }
            const bool ended = isGuest(pid) && (kill(pid, SIGKILL) == 0);
            state->lastReason.store(static_cast<uint32_t>(decision.reason), std::memory_order_relaxed);
            state->off.store(off ? 1U : 0U, std::memory_order_relaxed);
            state->restarts.store(static_cast<uint32_t>(guardian.restarts()), std::memory_order_release);
            sdv::guardian::Notice notice;
            notice.restarts = static_cast<uint32_t>(guardian.restarts());
            notice.reason = static_cast<uint32_t>(decision.reason);
            notice.off = off;
            const std::size_t told = notices.notify(notice);
            std::printf("guardian: %llu ms: the Linux guest (process %d): %s: %s%s; %zu subscribers told\n", static_cast<unsigned long long>(nowMs), static_cast<int>(pid),
                        nameOf(decision.reason), off ? "switched off after too many restarts" : "restarted", ended ? "" : " (it could not be ended)", told);
            std::fflush(stdout);
        }
        const timespec pause{0, kPollNs};
        nanosleep(&pause, nullptr);
    }
}
