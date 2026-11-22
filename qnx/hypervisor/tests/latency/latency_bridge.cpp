/* Host side of placement B of the end-to-end latency measurement (docs/studies/S14; C++17). Stands for the gateway's USB driver when the safety core
 * is a guest: reads the wire bytes from its standard input (from latency_feeder) and copies them into the ring that the guest core reads. It does not
 * look inside the bytes. Waits for the guest to create the ring.
 *   latency_bridge <priority> */
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include "../../host/mapped_region.hpp"
#include "../../ui/common/parse.hpp"
#include "latency_common.hpp"

namespace {

/* Lines up the guest's counter with the host's (ClockSync in latency_common.hpp): up to `kRounds` exchanges, the one with the shortest round trip wins.
 * A round with no answer within 20 ms is skipped (the guest was busy: the first answer after the start is slow). False if fewer than
 * kMinAnswers rounds were answered. */
bool measureOffset(sdv::latency::ByteRing& ring, std::uint32_t& seq, std::int64_t& offsetCycles, std::uint64_t& roundTripCycles)
{
    constexpr int kRounds = 2000;
    constexpr int kMinAnswers = 100;
    std::uint64_t best = ~std::uint64_t{0};
    int answers = 0;
    for (int round = 0; round < kRounds; ++round) {
        ++seq;
        const std::uint64_t t1 = sdv::latency::cyclesNow();
        ring.sync.pingSeq.store(seq, std::memory_order_release);
        std::uint64_t t2 = t1;
        bool answered = false;
        while (!answered && (sdv::latency::cyclesToUs(t2 - t1) < 20000.0)) {
            answered = (ring.sync.pongSeq.load(std::memory_order_acquire) == seq);
            t2 = sdv::latency::cyclesNow();
        }
        if (!answered) {
            continue;
        }
        ++answers;
        const std::uint64_t guest = ring.sync.guestCycles.load(std::memory_order_relaxed);
        if ((t2 - t1) < best) {
            best = t2 - t1;
            offsetCycles = static_cast<std::int64_t>(guest) - static_cast<std::int64_t>(t1 + ((t2 - t1) / 2U));
        }
    }
    roundTripCycles = best;
    std::fprintf(stderr, "latency_bridge: clock exchange: %d of %d answered, shortest round trip %.1f us\n", answers, kRounds, sdv::latency::cyclesToUs(best));
    return answers >= kMinAnswers;
}

}  // namespace

int main(int argc, char** argv)
{
    int priority = 0;
    if ((argc != 2) || !sdv::ui::parseInteger(std::string_view(argv[1]), priority) || (priority < 1)) {
        std::fprintf(stderr, "usage: latency_bridge <priority>\n");
        return 2;
    }
    sdv::host::MappedRegion region;
    for (int tries = 0; !region.map(sdv::latency::hostRegionName(sdv::latency::kGuestRingRegion), sizeof(sdv::latency::ByteRing), true, true); ++tries) {
        if (tries > 600) {
            std::fprintf(stderr, "latency_bridge: the guest's ring does not exist\n");
            return 1;
        }
        usleep(100000);
    }
    sdv::latency::ByteRing* const ring = region.at<sdv::latency::ByteRing>(0U);
    if (!sdv::latency::setRealtimePriority(priority)) {
        std::fprintf(stderr, "latency_bridge: cannot set priority %d\n", priority);
        return 1;
    }

    sdv::latency::InputTable* const table = sdv::latency::mapShared<sdv::latency::InputTable>(sdv::latency::kInputName);
    if (table == nullptr) {
        std::fprintf(stderr, "latency_bridge: cannot map the shared table\n");
        return 1;
    }
    std::uint32_t syncSeq = ring->sync.pingSeq.load(std::memory_order_acquire);
    std::int64_t offsetCycles = 0;
    std::uint64_t roundTripCycles = 0U;
    if (!measureOffset(*ring, syncSeq, offsetCycles, roundTripCycles)) {
        std::fprintf(stderr, "latency_bridge: the guest does not answer the clock exchange\n");
        return 1;
    }
    table->guestOffsetCycles.store(offsetCycles, std::memory_order_release);
    table->guestSyncRoundTripCycles.store(roundTripCycles, std::memory_order_release);
    std::printf("latency_bridge: guest counter minus host counter = %.1f us (round trip %.1f us)\n", sdv::latency::cyclesToUs(static_cast<std::uint64_t>(offsetCycles < 0 ? -offsetCycles : offsetCycles)) * (offsetCycles < 0 ? -1.0 : 1.0),
                sdv::latency::cyclesToUs(roundTripCycles));
    constexpr std::uint32_t kSize = static_cast<std::uint32_t>(sdv::latency::ByteRing{}.data.size());
    ring->stop.store(0U, std::memory_order_release);
    std::uint32_t head = ring->head.load(std::memory_order_relaxed);   // continue where an earlier run stopped
    std::uint64_t bytes = 0U;
    std::uint64_t fullWaits = 0U;
    std::array<std::uint8_t, 256> chunk{};
    for (;;) {
        const ssize_t n = read(STDIN_FILENO, chunk.data(), chunk.size());
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (n == 0) {
            break;
        }
        for (ssize_t i = 0; i < n; ++i) {
            while ((head - ring->tail.load(std::memory_order_acquire)) >= kSize) {
                if (fullWaits++ == 0U) {   // the guest is not taking the bytes: say how it looks the first time
                    std::fprintf(stderr, "latency_bridge: ring full at head %u, tail %u\n", head, ring->tail.load(std::memory_order_acquire));
                }
            }
            ring->data[head % kSize] = chunk[static_cast<std::size_t>(i)];
            ++head;
        }
        std::atomic_thread_fence(std::memory_order_release);
        ring->head.store(head, std::memory_order_release);
        bytes += static_cast<std::uint64_t>(n);
    }
    std::int64_t offsetEndCycles = 0;
    std::uint64_t roundTripEndCycles = 0U;
    if (measureOffset(*ring, syncSeq, offsetEndCycles, roundTripEndCycles)) {
        table->guestOffsetEndCycles.store(offsetEndCycles, std::memory_order_release);
        std::printf("latency_bridge: offset drift over the run %.1f us\n", sdv::latency::cyclesToUs(static_cast<std::uint64_t>(offsetEndCycles > offsetCycles ? offsetEndCycles - offsetCycles : offsetCycles - offsetEndCycles)));
    }
    ring->stop.store(1U, std::memory_order_release);   // the guest core has read everything up to head when it sees this
    std::printf("latency_bridge: %llu bytes copied, ring full %llu times\n", static_cast<unsigned long long>(bytes),
                static_cast<unsigned long long>(fullWaits));
    return 0;
}
