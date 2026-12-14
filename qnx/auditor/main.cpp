/* The auditor, version 1, as a process on the QNX host (qnx/auditor/README.md; C++17).
 *   auditor <log|-> [priority [seconds [flaw_dir]]]
 *   log       the file the record is appended to, one event per line, or `-` for standard output
 *   priority  SCHED_FIFO priority (QNX 1..255); it should be below the safety core's; without it the process keeps the priority it was started with
 *   seconds   stop after this long (0 or missing: until stopped)
 *   flaw_dir  a directory on a disk that survives a restart (it must exist): when a flaw is found, the 5 s before it and what follows until things are quiet are written
 *             there, one file per episode (flaw_recorder.hpp). Without it nothing is written beyond the log.
 * Waits for the region the safety core publishes, maps it read-only and looks at it every 20 ms. A line is: host time in ms, a tab, the kind of event, a tab, the detail.
 * A summary line is added every 5 seconds, so that a silent log can be told from a dead auditor. The partition guardian's actions are read from its region and
 * are also told at once by QNX message passing (guardian_listener.hpp); both are recorded, so that each can be checked against the other. */
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <utility>
#include <vector>

#include "../guardian/guardian_notice.hpp"
#include "../guardian/guardian_state.hpp"
#include "auditor.hpp"
#include "flaw_recorder.hpp"
#include "guardian_listener.hpp"
#ifdef SDV_FAULT_INJECTION
#include "runaway.hpp"
#endif

namespace {

constexpr long kObservePeriodNs = 20L * 1000L * 1000L;
constexpr uint64_t kSummaryPeriodMs = 5000U;
constexpr uint64_t kAttachRetryMs = 500U;
constexpr uint64_t kTracePeriodMs = 100U;   // the recorder keeps a compact state line this often, for the seconds before a flaw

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
    struct stat info{};
    if ((fstat(fd, &info) != 0) || (info.st_size < static_cast<off_t>(sizeof(sdv::core::Region)))) {   // not yet sized by the core: reading it would fault
        close(fd);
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

/* The partition guardian's region, read-only; nullptr while there is none. */
const sdv::guardian::State* mapGuardian()
{
    const int fd = shm_open(sdv::guardian::kStateName, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &info) == 0) && (info.st_size >= static_cast<off_t>(sizeof(sdv::guardian::State)))) {
        mapped = mmap(nullptr, sizeof(sdv::guardian::State), PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<const sdv::guardian::State*>(mapped);
}

std::string makeLine(uint64_t hostMs, const char* kind, const char* detail)
{
    char text[512];
    std::snprintf(text, sizeof(text), "%llu\t%s\t%s", static_cast<unsigned long long>(hostMs), kind, detail);
    return std::string(text);
}

void write(FILE* log, uint64_t hostMs, const char* kind, const char* detail)
{
    std::fprintf(log, "%s\n", makeLine(hostMs, kind, detail).c_str());
    std::fflush(log);
}

/* Carries out what the recorder asks for on the disk: one file open at a time, synced when asked and always before it is closed. */
class DumpWriter {
public:
    explicit DumpWriter(std::string directory) : directory_(std::move(directory)) {}
    ~DumpWriter() { closeFile(); }
    DumpWriter(const DumpWriter&) = delete;
    DumpWriter& operator=(const DumpWriter&) = delete;

    /* Returns nullptr, or a text for the log when the file could not be opened. */
    const char* apply(const sdv::auditor::DumpAction& action)
    {
        if (action.close) {
            closeFile();
        }
        if (action.open) {
            const std::string path = directory_ + "/" + action.name;
            file_ = std::fopen(path.c_str(), "w");
            if (file_ == nullptr) {
                return std::strerror(errno);
            }
        }
        if (file_ == nullptr) {
            return nullptr;
        }
        for (const std::string& line : action.lines) {
            std::fprintf(file_, "%s\n", line.c_str());
        }
        std::fflush(file_);
        if (action.sync) {
            fsync(fileno(file_));
        }
        return nullptr;
    }

private:
    void closeFile()
    {
        if (file_ != nullptr) {
            std::fflush(file_);
            fsync(fileno(file_));
            std::fclose(file_);
            file_ = nullptr;
        }
    }
    std::string directory_;
    FILE* file_ = nullptr;
};

}  // namespace

int main(int argc, char** argv)
{
    if ((argc < 2) || (argc > 5)) {
        std::fprintf(stderr, "usage: auditor <log|-> [priority [seconds [flaw_dir]]]\n");
        return 2;
    }
    FILE* const log = (std::strcmp(argv[1], "-") == 0) ? stdout : std::fopen(argv[1], "a");
    if (log == nullptr) {
        std::fprintf(stderr, "auditor: cannot open the log %s (%s)\n", argv[1], std::strerror(errno));
        return 1;
    }
    const int priority = (argc > 2) ? std::atoi(argv[2]) : 0;
    const long seconds = (argc > 3) ? std::atol(argv[3]) : 0;
    const bool recordFlaws = (argc > 4);
    if (recordFlaws && (access(argv[4], W_OK) != 0)) {
        std::fprintf(stderr, "auditor: the flaw directory %s does not exist or cannot be written (%s)\n", argv[4], std::strerror(errno));
        return 1;
    }
    DumpWriter dumps(recordFlaws ? argv[4] : "");
    sdv::auditor::FlawRecorder recorder;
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
#ifdef SDV_FAULT_INJECTION
    write(log, startMs, "development_build", sdv::auditor::armRunaway() ? "runs away on SIGUSR1" : "cannot arm the runaway");
#endif
    const sdv::core::Region* region = nullptr;
    sdv::auditor::Auditor auditor;
    std::vector<sdv::auditor::Event> events;
    uint64_t nextSummaryMs = startMs + kSummaryPeriodMs;
    uint64_t nextAttachMs = startMs;
    uint64_t nextTraceMs = startMs;

    const sdv::guardian::State* guardian = nullptr;
    uint64_t nextGuardianMs = startMs;
    uint32_t guardianRestarts = 0U;
    bool guestOff = false;
    bool guardianRead = false;   // what the guardian had already done when it was first read is noted as such, not as new: this auditor may have been restarted
    sdv::auditor::GuardianListener listener;
    if (!listener.start()) {
        write(log, startMs, "guardian_notices_off", std::strerror(errno));
    }
    uint32_t noticesSeen = 0U;
    bool subscribed = false;

    // One line goes to the log (unless it is a trace line), then to the recorder, and what the recorder asks for goes to the disk.
    auto record = [&](uint64_t hostMs, const char* kind, const std::string& detail, bool toLog, bool flaw) {
        if (toLog) {
            write(log, hostMs, kind, detail.c_str());
        }
        if (!recordFlaws) {
            return;
        }
        sdv::auditor::DumpAction action;
        recorder.add(hostMs, makeLine(hostMs, kind, detail.c_str()), flaw, action);
        if (action.skipped) {
            write(log, hostMs, "dump_skipped", "the limit on files for this run is reached; this flaw is in the log only");
        }
        const char* const failure = dumps.apply(action);
        if (failure != nullptr) {
            write(log, hostMs, "dump_failed", failure);
        } else if (action.open) {
            write(log, hostMs, "dump_opened", action.name.c_str());
        }
    };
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
            record(event.hostMs, event.kind.c_str(), event.detail, true, sdv::auditor::isFlaw(event.kind));
        }
        if ((guardian == nullptr) && (nowMs >= nextGuardianMs)) {   // what the partition guardian did, for the same record
            guardian = mapGuardian();
            nextGuardianMs = nowMs + kAttachRetryMs;
        }
        if ((guardian != nullptr) && (guardian->magic.load(std::memory_order_acquire) == sdv::guardian::kStateMagic)) {
            const uint32_t restarts = guardian->restarts.load(std::memory_order_acquire);
            const bool off = guardian->off.load(std::memory_order_relaxed) != 0U;
            if (!guardianRead) {
                guardianRead = true;
                guardianRestarts = restarts;
                guestOff = off;
                record(nowMs, "guardian_attached", "restarts so far " + std::to_string(restarts) + (off ? ", the guest switched off" : ""), true, false);
            }
            if (restarts > guardianRestarts) {
                record(nowMs, "guest_restarted", "by the guardian, restart " + std::to_string(restarts) + ", reason " + std::to_string(guardian->lastReason.load()), true, false);
            }
            guardianRestarts = restarts;
            if (off && !guestOff) {
                record(nowMs, "guest_off", "the guardian switched the Linux guest off, reason " + std::to_string(guardian->lastReason.load()), true, false);
            }
            guestOff = off;
        }
        if (listener.subscribed() != subscribed) {   // the guardian's notices, as they come
            subscribed = !subscribed;
            record(nowMs, subscribed ? "guardian_subscribed" : "guardian_unsubscribed", subscribed ? "its notices come by message passing" : "the guardian is not answering",
                   true, false);
        }
        const uint32_t notices = listener.count();
        if (notices != noticesSeen) {
            const sdv::guardian::Notice notice = sdv::guardian::unpackNotice(listener.newest());
            std::string detail = "restart " + std::to_string(notice.restarts) + ", reason " + std::to_string(notice.reason) + (notice.off ? ", the guest switched off" : "");
            if ((notices - noticesSeen) > 1U) {
                detail += ", " + std::to_string(notices - noticesSeen - 1U) + " earlier notices not read in time";
            }
            record(nowMs, "guardian_told", detail, true, false);
            noticesSeen = notices;
        }
        if (nowMs >= nextSummaryMs) {
            nextSummaryMs = nowMs + kSummaryPeriodMs;
            record(nowMs, "summary", auditor.summary(nowMs), true, false);
        }
        if (nowMs >= nextTraceMs) {
            nextTraceMs = nowMs + kTracePeriodMs;
            record(nowMs, "trace", auditor.trace(), false, false);
        }
#ifdef SDV_FAULT_INJECTION
        if (sdv::auditor::runawayRequested()) {
            write(log, monotonicMs(), "runaway_started", "busy loops, as asked");
            sdv::auditor::runAway();
            write(log, monotonicMs(), "runaway_ended", "");
        }
#endif
        if (recordFlaws) {
            sdv::auditor::DumpAction action;
            recorder.tick(nowMs, action);
            dumps.apply(action);
        }
        sleepNs(kObservePeriodNs);
    }
    if (recordFlaws) {
        sdv::auditor::DumpAction action;
        recorder.finish(action);
        dumps.apply(action);
    }
    write(log, monotonicMs(), "auditor_stopped", "");
    return 0;
}
