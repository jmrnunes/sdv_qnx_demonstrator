#include "other_faults.hpp"

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "catalogue.hpp"

namespace sdv::fault {

namespace {

constexpr std::size_t kCommandLineSize = 512U;
constexpr std::size_t kPathSize = 64U;
constexpr std::size_t kBlockBytes = 16U * 1024U * 1024U;
constexpr std::size_t kBlocks = 512U;   // more than the board's memory

/* The arguments of a process, each ended by a zero, as /proc gives them; returns the number of bytes, 0 if they cannot be read. */
std::size_t commandLine(pid_t pid, std::array<char, kCommandLineSize>& out) noexcept
{
    char path[kPathSize];
    std::snprintf(path, sizeof(path), "/proc/%d/cmdline", static_cast<int>(pid));
    const int fd = open(path, O_RDONLY);
    if (fd < 0) {
        return 0U;
    }
    const ssize_t got = read(fd, out.data(), out.size() - 1U);
    close(fd);
    if (got <= 0) {
        return 0U;
    }
    out[static_cast<std::size_t>(got)] = '\0';
    return static_cast<std::size_t>(got);
}

/* Is it `program`, with an argument that contains `argument` if one is asked for? */
bool is(pid_t pid, const char* program, const char* argument) noexcept
{
    std::array<char, kCommandLineSize> line{};
    const std::size_t size = commandLine(pid, line);
    if (size == 0U) {
        return false;
    }
    const char* const slash = std::strrchr(line.data(), '/');
    if (std::strcmp((slash != nullptr) ? (slash + 1) : line.data(), program) != 0) {
        return false;
    }
    if (argument == nullptr) {
        return true;
    }
    for (std::size_t at = std::strlen(line.data()) + 1U; at < size; at += std::strlen(line.data() + at) + 1U) {
        if (std::strstr(line.data() + at, argument) != nullptr) {
            return true;
        }
    }
    return false;
}

/* The first process that is the one asked for, 0 if there is none. */
pid_t find(const char* program, const char* argument, pid_t after) noexcept
{
    DIR* const processes = opendir("/proc");
    if (processes == nullptr) {
        return 0;
    }
    pid_t found = 0;
    for (const dirent* entry = readdir(processes); entry != nullptr; entry = readdir(processes)) {
        const pid_t pid = static_cast<pid_t>(std::atol(entry->d_name));
        if ((pid > after) && ((found == 0) || (pid < found)) && (pid != getpid()) && is(pid, program, argument)) {
            found = pid;
        }
    }
    closedir(processes);
    return found;
}

/* The free memory of the board in bytes, as QNX gives it: the size of /proc. */
std::uint64_t freeBytes() noexcept
{
    struct stat status{};
    return (stat("/proc", &status) == 0) ? static_cast<std::uint64_t>(status.st_size) : 0U;
}

std::atomic<bool> memoryTaken{false};

void* takeMemory(void* argument)
{
    const std::uint32_t durationMs = *static_cast<const std::uint32_t*>(argument);
    sched_param param{};
    param.sched_priority = sdv::injection::kOrdinaryPriority;
    static_cast<void>(pthread_setschedparam(pthread_self(), SCHED_RR, &param));
    static std::array<void*, kBlocks> blocks{};
    const std::uint64_t leave = static_cast<std::uint64_t>(sdv::injection::kMemoryLeftMb) * 1024U * 1024U;
    const std::uint64_t before = freeBytes();
    std::size_t count = 0U;
    while ((count < blocks.size()) && (freeBytes() > (leave + kBlockBytes))) {
        void* const block = mmap(nullptr, kBlockBytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, NOFD, 0);
        if (block == MAP_FAILED) {
            break;
        }
        std::memset(block, 0x5A, kBlockBytes);
        blocks[count++] = block;
    }
    std::printf("fault_agent: %llu MB free before, %llu MB after taking %zu MB\n", static_cast<unsigned long long>(before / (1024U * 1024U)),
                static_cast<unsigned long long>(freeBytes() / (1024U * 1024U)), count * (kBlockBytes / (1024U * 1024U)));
    std::fflush(stdout);
    usleep(static_cast<useconds_t>(durationMs) * 1000U);
    while (count != 0U) {
        static_cast<void>(munmap(blocks[--count], kBlockBytes));
    }
    memoryTaken.store(false);
    return nullptr;
}

}  // namespace

bool signalProcess(const char* program, const char* argument, int signal) noexcept
{
    bool sent = false;
    for (pid_t pid = find(program, argument, 0); pid != 0; pid = find(program, argument, pid)) {
        sent = (kill(pid, signal) == 0) || sent;
    }
    return sent;
}

bool Frozen::start(std::uint64_t untilMs) noexcept
{
    outcome_ = Outcome::Pending;
    const pid_t pid = find(program_, argument_, 0);
    if ((pid == 0) || (stops_ && (kill(pid, SIGSTOP) != 0))) {
        return false;
    }
    pid_ = pid;
    untilMs_ = untilMs;
    return true;
}

void Frozen::poll(std::uint64_t nowMs) noexcept
{
    if ((pid_ == 0) || (stops_ && (nowMs < untilMs_))) {
        return;
    }
    const bool there = is(pid_, program_, argument_);
    if (there && (nowMs < untilMs_)) {
        return;
    }
    if (there) {   // still the same process: nothing replaced it
        if (stops_) {
            static_cast<void>(kill(pid_, SIGCONT));
        }
        outcome_ = Outcome::Left;
        std::printf("fault_agent: the %s was not replaced%s\n", what_, stops_ ? " and has been let go" : "");
    } else {
        outcome_ = Outcome::Replaced;
        std::printf("fault_agent: the %s has been replaced\n", what_);
    }
    std::fflush(stdout);
    pid_ = 0;
}

std::uint16_t Frozen::report(std::uint16_t code) const noexcept
{
    if (outcome_ == Outcome::Pending) {
        return 0U;
    }
    return (outcome_ == Outcome::Replaced) ? code : static_cast<std::uint16_t>(code | sdv::injection::kBreachBit);
}

bool useUpMemory(std::uint32_t durationMs) noexcept
{
    if (memoryTaken.exchange(true)) {
        return false;
    }
    static std::uint32_t duration = 0U;
    duration = durationMs;
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    pthread_attr_setdetachstate(&attributes, PTHREAD_CREATE_DETACHED);
    pthread_t thread{};
    const bool started = pthread_create(&thread, &attributes, takeMemory, &duration) == 0;
    pthread_attr_destroy(&attributes);
    if (!started) {
        memoryTaken.store(false);
    }
    return started;
}

}  // namespace sdv::fault
