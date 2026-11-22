/* Shared parts of the end-to-end latency measurement (docs/studies/S14; C++17, QNX): the cycle counter, the shared-memory layout, a real-time
 * priority helper and a histogram. The programs are latency_feeder (stands for the gateway's USB driver), latency_core (the receiving side
 * of the safety core, reduced to what the timing needs) and latency_reader (a consumer of the shared vehicle state):
 *
 *   latency_feeder --pipe--> latency_core --shared state--> latency_reader
 *        |                                                        ^
 *        +--------- shared table: when each frame was sent -------+
 *
 * Every time stamp is the cycle counter of the QNX host (ClockCycles), which does not depend on the 1 ms tick and is the same on every CPU.
 * The test code is separate from the safety core and is never part of it.
 * Names: units are in the names (...Cycles, ...Us, ...Ms), see docs/architecture/naming_convention.md. */
#ifndef SDV_LATENCY_COMMON_HPP
#define SDV_LATENCY_COMMON_HPP
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/stat.h>
#include <sys/syspage.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

namespace sdv::latency {

/* ---- time ---------------------------------------------------------------------------------------------------------------------- */

inline std::uint64_t cyclesNow() noexcept
{
    return ClockCycles();
}

inline std::uint64_t cyclesPerSecond() noexcept
{
    return SYSPAGE_ENTRY(qtime)->cycles_per_sec;
}

inline double cyclesToUs(std::uint64_t cycles) noexcept
{
    return (1.0e6 * static_cast<double>(cycles)) / static_cast<double>(cyclesPerSecond());
}

/* ---- real-time priority -------------------------------------------------------------------------------------------------------- */

/* The calling thread runs with the first-in-first-out policy at `priority` (QNX: 1 to 255; a normal process has 10). False if refused. */
inline bool setRealtimePriority(int priority) noexcept
{
    sched_param param{};
    param.sched_priority = priority;
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) == 0;
}

/* ---- shared memory (POSIX shared-memory objects under /dev/shmem, created by whichever program starts first) ----------------------- */

constexpr const char* kStateName = "/sdv_lat_state";
constexpr const char* kInputName = "/sdv_lat_in";
constexpr std::uint32_t kInputSlotCount = 4096U;   // power of two: slot = counter & (kInputSlotCount - 1)

/* What the core publishes. Same fields as the dummy vehicle state of docs/architecture/link_frame.md (type 1). */
struct VehicleState {
    std::uint32_t counter{0U};
    std::uint32_t timestampMs{0U};
    std::array<std::uint16_t, 4> cornerMm{};
    std::uint16_t speedMmPerS{0U};
    std::uint8_t flags{0U};
    std::uint8_t unused{0U};
};

/* One published state with the stamps of the core. `sequence` makes it a seqlock: the single writer makes it odd while it writes and even
 * afterwards; a reader copies the slot and keeps the copy only if the number was even and the same before and after. */
struct StateSlot {
    std::atomic<std::uint32_t> sequence{0U};
    VehicleState state{};
    std::uint64_t arrivalCycles{0U};     // the core's read() returned with the last byte of the frame
    std::uint64_t publishedCycles{0U};   // the state was written
};

/* When the feeder sent each frame. `runId` and `counter` tell a current entry from one left by an earlier run. */
struct InputEntry {
    std::uint64_t sentCycles{0U};
    std::uint32_t counter{0U};
    std::uint32_t runId{0U};
};

/* `startCycles` is when the run began: a state published before it is left over from an earlier run and is ignored by the reader. */
struct InputTable {
    std::atomic<std::uint64_t> startCycles{0U};
    std::atomic<std::uint32_t> runId{0U};
    std::atomic<std::int64_t> guestOffsetCycles{0};      // guest counter minus host counter, measured before the stream (placement B)
    std::atomic<std::int64_t> guestOffsetEndCycles{0};   // the same, after the stream: the difference shows drift
    std::atomic<std::uint64_t> guestSyncRoundTripCycles{0U};   // the shortest round trip of the exchange before the stream: the uncertainty is half of it
    std::array<InputEntry, kInputSlotCount> entries{};
};

/* Placement B (the core in a QNX guest): regions created by the guest through the shmem vdev, seen by the host under /dev/shmem/QVMSHM-<name>. Each starts with
 * the control page of the vdev (4 kB); the structures below follow it. */
constexpr const char* kGuestStateRegion = "sdv-lat-state";   // a StateSlot, written by the guest core, read by latency_reader
constexpr const char* kGuestRingRegion = "sdv-lat-ring";     // a ByteRing, written by latency_bridge, read by the guest core

/* The name under which the host sees a region the guest created under `guestName` (see host/demo.sh: QVMSHM-lxfb). */
inline std::string hostRegionName(const char* guestName)
{
    return std::string("QVMSHM-") + guestName;
}

/* The wire bytes from the host's bridge to the guest. One writer (the host: head), one reader (the guest: tail); both are free-running counts of
 * bytes, the place in `data` is the count modulo its size. Only plain loads and stores are used (the memory is a device mapping in the guest). */
/* Lining up the guest's cycle counter with the host's: the host writes a number to `pingSeq`; the guest answers by writing its counter to
 * `guestCycles` and then the same number to `pongSeq`. The host reads its own counter before the ping and after the answer, and takes the
 * answer to have been made halfway between them; the exchange with the shortest round trip gives the offset, to within half that time. */
struct ClockSync {
    std::atomic<std::uint32_t> pingSeq{0U};
    std::atomic<std::uint32_t> pongSeq{0U};
    std::atomic<std::uint64_t> guestCycles{0U};
};

struct ByteRing {
    std::atomic<std::uint32_t> head{0U};
    std::atomic<std::uint32_t> stop{0U};   // set by the bridge when the stream has ended: the guest core prints its counts and exits
    std::array<std::uint8_t, 56> unused{};
    std::atomic<std::uint32_t> tail{0U};
    std::array<std::uint8_t, 4096> data{};
    ClockSync sync{};
};

/* Opens (or creates) the shared object `name` of the size of T and maps it. nullptr on failure. */
template <typename T>
T* mapShared(const char* name) noexcept
{
    const int fd = shm_open(name, O_RDWR | O_CREAT, 0666);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    if ((fstat(fd, &info) != 0) || ((static_cast<std::size_t>(info.st_size) < sizeof(T)) && (ftruncate(fd, static_cast<off_t>(sizeof(T))) != 0))) {
        close(fd);
        return nullptr;
    }
    void* const mapped = mmap(nullptr, sizeof(T), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<T*>(mapped);
}

/* ---- histogram ----------------------------------------------------------------------------------------------------------------- */

/* Delays in whole microseconds, counted in 1 us bins up to kBinCount - 1; anything longer goes into the last bin. The exact maximum and
 * the frame counter at which it happened are kept. Percentiles are therefore exact to 1 us up to 20 ms. */
class Histogram {
public:
    void add(double delayUs, std::uint32_t counter) noexcept
    {
        const double clamped = (delayUs < 0.0) ? 0.0 : delayUs;
        const std::size_t bin = std::min(static_cast<std::size_t>(clamped), kBinCount - 1U);
        ++bins_[bin];
        ++count_;
        sumUs_ += clamped;
        if (count_ == 1U || clamped < minUs_) {
            minUs_ = clamped;
        }
        if (clamped > maxUs_) {
            maxUs_ = clamped;
            maxCounter_ = counter;
        }
    }

    std::uint64_t count() const noexcept { return count_; }
    double maxUs() const noexcept { return maxUs_; }

    /* The delay below which `fraction` of the samples lie (0 if there are none). */
    double percentileUs(double fraction) const noexcept
    {
        if (count_ == 0U) {
            return 0.0;
        }
        const std::uint64_t wanted = static_cast<std::uint64_t>(fraction * static_cast<double>(count_ - 1U)) + 1U;
        std::uint64_t seen = 0U;
        for (std::size_t bin = 0U; bin < kBinCount; ++bin) {
            seen += bins_[bin];
            if (seen >= wanted) {
                return static_cast<double>(bin);
            }
        }
        return maxUs_;
    }

    /* How many samples took longer than `limitUs`. */
    std::uint64_t countOver(double limitUs) const noexcept
    {
        std::uint64_t over = 0U;
        for (std::size_t bin = static_cast<std::size_t>(limitUs) + 1U; bin < kBinCount; ++bin) {
            over += bins_[bin];
        }
        return over;
    }

    void print(const char* label, double thresholdUs) const noexcept
    {
        if (count_ == 0U) {
            std::printf("  %-22s no samples\n", label);
            return;
        }
        std::printf("  %-22s n=%llu  min %.1f  mean %.1f  p50 %.0f  p99 %.0f  p99.9 %.0f  p99.99 %.0f  max %.1f (frame %u)  over %.0fus: %llu  [us]\n",
                    label, static_cast<unsigned long long>(count_), minUs_, sumUs_ / static_cast<double>(count_), percentileUs(0.5),
                    percentileUs(0.99), percentileUs(0.999), percentileUs(0.9999), maxUs_, static_cast<unsigned>(maxCounter_), thresholdUs,
                    static_cast<unsigned long long>(countOver(thresholdUs)));
    }

private:
    static constexpr std::size_t kBinCount = 20001U;
    std::array<std::uint64_t, kBinCount> bins_{};
    std::uint64_t count_{0U};
    double sumUs_{0.0};
    double minUs_{0.0};
    double maxUs_{0.0};
    std::uint32_t maxCounter_{0U};
};

}  // namespace sdv::latency
#endif
