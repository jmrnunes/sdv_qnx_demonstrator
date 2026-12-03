/* The fault agent: carries out the faults inside the Pi (docs/architecture/fault_injection.md, qnx/fault_agent/README.md; C++17, QNX). A test program of the
 * development build: it is not part of the item and is not in a production image.
 *   fault_agent [seconds]      seconds: stop after this long (0 or missing: run until stopped)
 * It reads the test code from the safety core's shared region and, for a test with a fault inside the Pi (injection/catalogue.hpp), kills the core, keeps the
 * processors busy or writes a false demand into the region; or it makes other software fail beside the core: the auditor, the cluster, the Linux guest, or the
 * free memory. The faults are in other_faults.hpp. While it does, it notes the test's number in its own region (fault_report.hpp). It runs above the
 * safety core, so that it keeps control while the processors are busy; every load ends by itself after the test's duration. */
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syspage.h>
#include <sys/wait.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <new>

#include "agent_logic.hpp"
#include "fault_report.hpp"
#include "linux_attack.hpp"
#include "other_faults.hpp"
#include "vehicle_state.hpp"

namespace {

using sdv::core::Region;
using sdv::injection::PiFault;

constexpr int kCorePriority = 50;                      // as the boot script starts the safety core
constexpr int kAgentPriority = 60;
constexpr uint64_t kCodeMaxAgeMs = 500U;
constexpr long kPollNs = 1000000L;                     // 1 ms
constexpr uint32_t kLongestLoadMs = 3000U;             // no load lasts longer, whatever the list says
constexpr uint64_t kRepairMs = 200U;

std::atomic<uint64_t> loadEndsMs{0U};

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

bool setPriority(int priority, int policy = SCHED_FIFO) noexcept
{
    sched_param param{};
    param.sched_priority = priority;
    return pthread_setschedparam(pthread_self(), policy, &param) == 0;
}

/* The safety core's region, for reading or for writing; nullptr until the core has made it. */
Region* mapRegion(bool forWriting) noexcept
{
    const int fd = shm_open(sdv::core::kRegionName, forWriting ? O_RDWR : O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat status{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &status) == 0) && (status.st_size >= static_cast<off_t>(sizeof(Region)))) {
        mapped = mmap(nullptr, sizeof(Region), forWriting ? (PROT_READ | PROT_WRITE) : PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<Region*>(mapped);
}

sdv::fault::FaultReport* createReport() noexcept
{
    const int fd = shm_open(sdv::fault::kReportName, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        return nullptr;
    }
    void* mapped = MAP_FAILED;
    if (ftruncate(fd, static_cast<off_t>(sizeof(sdv::fault::FaultReport))) == 0) {
        mapped = mmap(nullptr, sizeof(sdv::fault::FaultReport), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    }
    close(fd);
    if (mapped == MAP_FAILED) {
        return nullptr;
    }
    auto* const report = new (mapped) sdv::fault::FaultReport();
    report->magic.store(sdv::fault::kReportMagic, std::memory_order_release);
    return report;
}

void killCore() noexcept
{
    char name[] = "slay";
    char force[] = "-f";
    char quiet[] = "-Q";
    char signal[] = "-9";
    char core[] = "safety_core";
    char* const arguments[] = {name, force, quiet, signal, core, nullptr};
    pid_t child = 0;
    const int error = posix_spawnp(&child, name, nullptr, nullptr, arguments, environ);
    if (error != 0) {
        std::printf("fault_agent: cannot start slay (%s)\n", std::strerror(error));
        return;
    }
    int status = 0;
    static_cast<void>(waitpid(child, &status, 0));
}

struct Load {
    int priority = 0;
    int policy = SCHED_FIFO;
};

void* busy(void* argument)
{
    const Load& load = *static_cast<const Load*>(argument);
    if (setPriority(load.priority, load.policy)) {
        while (monotonicMs() < loadEndsMs.load(std::memory_order_relaxed)) {
        }
    }
    return nullptr;
}

/* One busy thread per processor at `priority`, until the load's end. First in, first out: a thread of the same priority gets no turn. Round robin: it shares,
 * as ordinary software does; this matters at the default priority, where the board's watchdog is fed (docs/architecture/fault_injection.md). */
void load(int priority, uint32_t durationMs, int policy = SCHED_FIFO) noexcept
{
    static Load level;
    level = Load{priority, policy};
    loadEndsMs.store(monotonicMs() + ((durationMs < kLongestLoadMs) ? durationMs : kLongestLoadMs));
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    for (unsigned cpu = 0U; cpu < static_cast<unsigned>(_syspage_ptr->num_cpu); ++cpu) {
        pthread_t thread{};
        const int error = pthread_create(&thread, &attributes, busy, &level);
        if (error != 0) {
            std::printf("fault_agent: cannot start a load thread (%s)\n", std::strerror(error));
        }
    }
    pthread_attr_destroy(&attributes);
}

/* The false demand: written over the remote's demands right after each write of the core, so the two do not write at the same time. */
class FalseDemand {
public:
    void start(uint64_t untilMs) noexcept
    {
        if (region_ == nullptr) {
            region_ = mapRegion(true);
            if (region_ == nullptr) {
                std::printf("fault_agent: the region cannot be opened for writing (%s)\n", std::strerror(errno));
                return;
            }
        }
        untilMs_ = untilMs;
        written_ = 0U;
        writing_ = true;
    }

    /* While it writes, the agent does not sleep between polls: the core computes its command within microseconds of a write of its own, so a write that
     * comes a millisecond later can be missed by command after command, depending on how the two periods happen to lie. */
    bool writing() const noexcept { return writing_; }

    void poll(uint64_t nowMs) noexcept
    {
        if (region_ == nullptr) {
            return;
        }
        auto& slot = region_->remote;
        const uint32_t sequence = slot.sequence.load(std::memory_order_acquire);
        if (writing_ && (nowMs < untilMs_)) {
            if (((sequence & 1U) == 0U) && (sequence != written_)) {
                sdv::core::RemoteDemands demands = slot.value;
                demands.throttlePct = sdv::injection::kFalseThrottlePct;
                demands.brakePct = 0U;
                sdv::core::publish(slot, demands, nowMs);
                written_ = sequence + 2U;
            }
            return;
        }
        // Afterwards: should the two writers ever have met, the slot's number could be left odd between the core's writes, and nothing could read it again.
        if (writing_) {
            writing_ = false;
            repairUntilMs_ = nowMs + kRepairMs;
            seenEven_ = false;
        }
        if (repairUntilMs_ != 0U) {
            seenEven_ = seenEven_ || ((sequence & 1U) == 0U);
            if (nowMs >= repairUntilMs_) {
                repairUntilMs_ = 0U;
                if (!seenEven_) {
                    slot.sequence.fetch_add(1U);
                    std::printf("fault_agent: the remote's slot was left odd and has been repaired\n");
                }
            }
        }
    }

private:
    Region* region_ = nullptr;
    bool writing_ = false;
    uint64_t untilMs_ = 0U;
    uint64_t repairUntilMs_ = 0U;
    uint32_t written_ = 0U;
    bool seenEven_ = false;
};

/* The number to note for `code`: for the faults whose outcome only the Pi sees it depends on what has happened. */
uint16_t toReport(const sdv::fault::LinuxAttack& linuxAttack, const sdv::fault::Frozen& hungGuest, const sdv::fault::Frozen& busyGuest, uint16_t code) noexcept
{
    const sdv::injection::Test* const test = sdv::injection::findTest(code);
    switch ((test != nullptr) ? test->piFault : PiFault::None) {
        case PiFault::WriteFromLinux:
            return linuxAttack.report(code);
        case PiFault::HangGuest:
            return hungGuest.report(code);
        case PiFault::BusyGuest:
            return busyGuest.report(code);
        default:
            return code;
    }
}

const char* nameOf(PiFault fault) noexcept
{
    switch (fault) {
        case PiFault::KillCore:
            return "killing the safety core";
        case PiFault::LoadBelow:
            return "loading every processor below the core's priority";
        case PiFault::LoadAbove:
            return "loading every processor above the core's priority";
        case PiFault::WriteDemand:
            return "writing a false demand into the shared region";
        case PiFault::KillAuditor:
            return "ending the auditor with a memory fault signal";
        case PiFault::RunawayAuditor:
            return "making the auditor run away";
        case PiFault::KillCluster:
            return "killing the instrument cluster";
        case PiFault::KillGuest:
            return "killing the Linux guest";
        case PiFault::FreezeGuest:
            return "freezing the Linux guest";
        case PiFault::LoadOrdinary:
            return "loading every processor at the priority of ordinary software";
        case PiFault::UseUpMemory:
            return "using up the free memory";
        case PiFault::WriteFromLinux:
            return "having the Linux guest write at the safety data";
        case PiFault::KillSerialDriver:
            return "killing the serial driver";
        case PiFault::HangCore:
            return "stopping the safety core as a hang would";
        case PiFault::HangGuest:
            return "stopping the Linux guest, for the guardian to replace";
        case PiFault::BusyGuest:
            return "having a program in the Linux guest take its processor";
        case PiFault::None:
            break;
    }
    return "-";
}

}  // namespace

int main(int argc, char** argv)
{
    const long seconds = (argc > 1) ? std::atol(argv[1]) : 0;
    if (!setPriority(kAgentPriority)) {
        std::fprintf(stderr, "fault_agent: cannot set priority %d (%s)\n", kAgentPriority, std::strerror(errno));
        return 1;
    }
    sdv::fault::FaultReport* const report = createReport();
    if (report == nullptr) {
        std::fprintf(stderr, "fault_agent: cannot make the region %s (%s)\n", sdv::fault::kReportName, std::strerror(errno));
        return 1;
    }
    std::printf("fault_agent: development build; waiting for test codes\n");
    std::fflush(stdout);

    sdv::fault::AgentLogic logic;
    FalseDemand falseDemand;
    sdv::fault::Frozen frozenGuest{"qvm", sdv::fault::kGuestMark, "Linux guest"};
    sdv::fault::Frozen frozenCore{"safety_core", nullptr, "safety core"};
    sdv::fault::Frozen hungGuest{"qvm", sdv::fault::kGuestMark, "hung Linux guest"};
    sdv::fault::Frozen busyGuest{"qvm", sdv::fault::kGuestMark, "busy Linux guest", false};
    sdv::fault::LinuxAttack linuxAttack;
    const Region* region = nullptr;
    const uint64_t startMs = monotonicMs();
    for (;;) {
        const uint64_t nowMs = monotonicMs();
        if (region == nullptr) {
            region = mapRegion(false);
        }
        const bool readable = (region != nullptr) && sdv::core::looksValid(*region);
        const uint16_t code = readable ? sdv::core::activeTestCode(*region, nowMs, kCodeMaxAgeMs) : static_cast<uint16_t>(0U);
        const sdv::fault::AgentLogic::Step step = logic.poll(code, nowMs);
        const bool stopsTheCore = (step.start == PiFault::KillCore) || (step.start == PiFault::HangCore) || (step.start == PiFault::KillSerialDriver);
        if ((step.report != 0U) && ((step.start == PiFault::None) || stopsTheCore)) {
            sdv::fault::note(*report, toReport(linuxAttack, hungGuest, busyGuest, step.report), nowMs);   // before a fault that stops the core
        }
        if (step.start != PiFault::None) {
            std::printf("fault_agent: %llu ms: test %u: %s\n", static_cast<unsigned long long>(nowMs), static_cast<unsigned>(code), nameOf(step.start));
            bool done = true;
            switch (step.start) {
                case PiFault::KillCore:
                    killCore();
                    break;
                case PiFault::LoadBelow:
                    load(kCorePriority - 1, step.durationMs);
                    break;
                case PiFault::LoadAbove:
                    load(kCorePriority + 1, step.durationMs);
                    break;
                case PiFault::LoadOrdinary:
                    load(sdv::injection::kOrdinaryPriority, step.durationMs, SCHED_RR);
                    break;
                case PiFault::WriteDemand:
                    falseDemand.start(nowMs + step.durationMs);
                    break;
                case PiFault::KillAuditor:
                    done = sdv::fault::signalProcess("auditor", nullptr, SIGSEGV);
                    break;
                case PiFault::RunawayAuditor:
                    done = sdv::fault::signalProcess("auditor", nullptr, SIGUSR1);
                    break;
                case PiFault::KillCluster:
                    done = sdv::fault::signalProcess("cluster_app", nullptr, SIGKILL);
                    break;
                case PiFault::KillGuest:
                    done = sdv::fault::signalProcess("qvm", sdv::fault::kGuestMark, SIGKILL);
                    break;
                case PiFault::FreezeGuest:
                    done = frozenGuest.start(nowMs + step.durationMs);
                    break;
                case PiFault::UseUpMemory:
                    done = sdv::fault::useUpMemory(step.durationMs);
                    break;
                case PiFault::WriteFromLinux:
                    done = readable && linuxAttack.start(*region);
                    break;
                case PiFault::KillSerialDriver:
                    done = sdv::fault::signalProcess("devc-serusb", nullptr, SIGKILL);
                    break;
                case PiFault::HangCore:
                    done = frozenCore.start(nowMs + step.durationMs);
                    break;
                case PiFault::HangGuest:
                    done = hungGuest.start(nowMs + sdv::injection::kGuestHangMs);
                    break;
                case PiFault::BusyGuest:
                    done = busyGuest.start(nowMs + step.durationMs) && linuxAttack.startBusy();
                    break;
                case PiFault::None:
                    break;
            }
            if (!done) {
                std::printf("fault_agent: that could not be done: nothing is reported\n");
                logic.abandon();
            } else if (!stopsTheCore) {
                sdv::fault::note(*report, toReport(linuxAttack, hungGuest, busyGuest, step.report), monotonicMs());
            }
            std::fflush(stdout);
        }
        frozenGuest.poll(monotonicMs());
        frozenCore.poll(monotonicMs());
        hungGuest.poll(monotonicMs());
        busyGuest.poll(monotonicMs());
        if (readable) {
            linuxAttack.poll(*region);
        }
        falseDemand.poll(monotonicMs());
        if ((seconds > 0) && (nowMs >= (startMs + (static_cast<uint64_t>(seconds) * 1000U)))) {
            break;
        }
        if (!falseDemand.writing()) {
            const timespec pause{0, kPollNs};
            nanosleep(&pause, nullptr);
        }
    }
    return 0;
}
