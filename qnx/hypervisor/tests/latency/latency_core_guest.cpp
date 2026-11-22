/* Placement B of the end-to-end latency measurement (docs/studies/S14; C++17): the receiving side of the safety core as a program of a QNX guest.
 * It is NOT the safety core; the logic is latency_core_logic.hpp, the same as the host's version. Creates two regions through the shmem vdev (see
 * tests/shm_guest.cpp, whose use of the factory page it follows): the ring the host's bridge fills and the slot the reader reads. Polls the ring
 * (no interrupt is used, so a CPU of the guest is busy for the whole run), decodes, publishes. Ends when the bridge sets `stop` (after the last
 * byte), or after <seconds> as a safety limit.
 *   latency_core_guest <factory-paddr-hex> <priority> <seconds> */
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <qvm/guest_shm.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

#include "../../ui/common/parse.hpp"
#include "latency_core_logic.hpp"

namespace {

/* Creates the region `name` of `bytes` after the control page through the factory and maps it; nullptr on failure. */
std::uint8_t* createRegion(volatile guest_shm_factory* factory, const char* name, std::size_t bytes)
{
    std::size_t length = 0U;
    for (; (length < (GUEST_SHM_MAX_NAME - 1U)) && (name[length] != '\0'); ++length) {
        factory->name[length] = name[length];
    }
    factory->name[length] = '\0';   // the field keeps the previous name: without the end mark a shorter name picks up the tail of the last one
    const std::size_t pages = (0x1000U + bytes + 4095U) / 4096U;
    guest_shm_create(factory, static_cast<unsigned>(pages));
    if (factory->status != GSS_OK) {
        std::fprintf(stderr, "latency_core_guest: cannot create %s (status %d)\n", name, static_cast<int>(factory->status));
        return nullptr;
    }
    // Not cached, on purpose: the host writes these pages through an uncached mapping, and a cached mapping here does not see the host's writes in time
    // (measured, docs/studies/S14 "Placement B": 3 of 3 runs failed with the default mapping, 3 of 3 worked with PROT_NOCACHE).
    void* const mapped = mmap(nullptr, pages * 4096U, PROT_READ | PROT_WRITE | PROT_NOCACHE, MAP_SHARED | MAP_PHYS, NOFD, static_cast<off_t>(factory->shmem));
    return (mapped == MAP_FAILED) ? nullptr : static_cast<std::uint8_t*>(mapped);
}

}  // namespace

int main(int argc, char** argv)
{
    std::uint64_t factoryPhysical = 0U;
    int priority = 0;
    std::int64_t seconds = 0;
    if ((argc != 4) || !sdv::ui::parseInteger(std::string_view(argv[1]), factoryPhysical, 16) || !sdv::ui::parseInteger(std::string_view(argv[2]), priority)
        || !sdv::ui::parseInteger(std::string_view(argv[3]), seconds) || (priority < 1) || (seconds < 1)) {
        std::fprintf(stderr, "usage: latency_core_guest <factory-paddr-hex> <priority> <seconds>\n");
        return 2;
    }
    if (ThreadCtl(_NTO_TCTL_IO, nullptr) == -1) {
        std::fprintf(stderr, "latency_core_guest: ThreadCtl failed (run as root)\n");
        return 1;
    }
    void* const factoryMap = mmap(nullptr, 0x1000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_PHYS, NOFD, static_cast<off_t>(factoryPhysical));
    if (factoryMap == MAP_FAILED) {
        std::fprintf(stderr, "latency_core_guest: cannot map the factory page\n");
        return 1;
    }
    volatile guest_shm_factory* const factory = static_cast<volatile guest_shm_factory*>(factoryMap);
    if (factory->signature != GUEST_SHM_SIGNATURE) {
        std::fprintf(stderr, "latency_core_guest: bad signature\n");
        return 1;
    }
    std::uint8_t* const stateBase = createRegion(factory, sdv::latency::kGuestStateRegion, sizeof(sdv::latency::StateSlot));
    std::uint8_t* const ringBase = createRegion(factory, sdv::latency::kGuestRingRegion, sizeof(sdv::latency::ByteRing));
    if ((stateBase == nullptr) || (ringBase == nullptr)) {
        return 1;
    }
    // The only place that turns mapped bytes into structures (the same deviation as host/mapped_region.hpp).
    sdv::latency::StateSlot* const slot = reinterpret_cast<sdv::latency::StateSlot*>(stateBase + 0x1000U);
    sdv::latency::ByteRing* const ring = reinterpret_cast<sdv::latency::ByteRing*>(ringBase + 0x1000U);
    if (!sdv::latency::setRealtimePriority(priority)) {
        std::fprintf(stderr, "latency_core_guest: cannot set priority %d\n", priority);
        return 1;
    }
    std::printf("latency_core_guest: regions ready, running %lld s at priority %d\n", static_cast<long long>(seconds), priority);
    std::fflush(stdout);

    constexpr std::uint32_t kSize = static_cast<std::uint32_t>(sdv::latency::ByteRing{}.data.size());
    sdv::latency::CoreLogic core(*slot);
    std::uint32_t tail = ring->head.load(std::memory_order_acquire);   // start with what is there now: bytes left by an earlier run are not ours
    ring->tail.store(tail, std::memory_order_release);
    const std::uint64_t endCycles = sdv::latency::cyclesNow() + (static_cast<std::uint64_t>(seconds) * sdv::latency::cyclesPerSecond());
    std::uint32_t idleLoops = 0U;
    std::uint32_t lastPing = ring->sync.pingSeq.load(std::memory_order_acquire);
    for (;;) {
        const std::uint32_t ping = ring->sync.pingSeq.load(std::memory_order_acquire);
        if (ping != lastPing) {   // the host lines up the two counters (ClockSync)
            ring->sync.guestCycles.store(sdv::latency::cyclesNow(), std::memory_order_relaxed);
            ring->sync.pongSeq.store(ping, std::memory_order_release);
            lastPing = ping;
        }
        const std::uint32_t head = ring->head.load(std::memory_order_acquire);
        if ((head == tail) && (ring->stop.load(std::memory_order_acquire) != 0U) && (ring->head.load(std::memory_order_acquire) == tail)) {
            break;   // the stream has ended and everything is read
        }
        if (head != tail) {
            const std::uint64_t arrivalCycles = sdv::latency::cyclesNow();
            while (tail != head) {
                core.feed(ring->data[tail % kSize], arrivalCycles);
                ++tail;
            }
            ring->tail.store(tail, std::memory_order_release);
            idleLoops = 0U;
        } else if ((++idleLoops & 0xFFFU) == 0U) {
            if (sdv::latency::cyclesNow() >= endCycles) {
                break;
            }
        }
    }
    core.print();
    return 0;
}
