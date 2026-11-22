/* Reader of the end-to-end latency measurement (docs/studies/S14; C++17): a consumer of the shared vehicle state that polls the slot (the way a
 * cluster or auditor reads it) and, for every new state, works out where the time went:
 *   sent -> arrival   the feeder's write until the core's read() returned (pipe and scheduling)
 *   arrival -> published   the core's decoding, checks and writing
 *   published -> seen   the core's write until this reader saw it (the reader's polling loop)
 *   total   sent -> seen
 * A frame the reader never saw (the core published two before it looked) is counted as missed and has no delay.
 *   latency_reader <seconds> <priority> [report_s [threshold_us [guest]]]
 * report_s: print the running figures every report_s seconds (for long runs); threshold_us: the delay counted as "over" (default 1000); the word
 * `guest`: placement B, the slot is the region the guest core created (read through an uncached mapping) instead of the host core's shared object. */
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "../../host/mapped_region.hpp"
#include "../../ui/common/parse.hpp"
#include "latency_common.hpp"

namespace {

using sdv::latency::Histogram;
using sdv::latency::InputTable;
using sdv::latency::StateSlot;
using sdv::latency::VehicleState;

/* Copies the slot if the single writer did not change it meanwhile. */
bool readSlot(const StateSlot& slot, VehicleState& state, std::uint64_t& arrivalCycles, std::uint64_t& publishedCycles) noexcept
{
    const std::uint32_t before = slot.sequence.load(std::memory_order_acquire);
    if ((before & 1U) != 0U) {
        return false;
    }
    state = slot.state;
    arrivalCycles = slot.arrivalCycles;
    publishedCycles = slot.publishedCycles;
    std::atomic_thread_fence(std::memory_order_acquire);
    return slot.sequence.load(std::memory_order_relaxed) == before;
}

struct Figures {
    Histogram toCore;
    Histogram inCore;
    Histogram toReader;
    Histogram total;
    std::uint64_t missed{0U};
    std::uint64_t inconsistent{0U};   // stamps out of order: not counted anywhere else
};

void printFigures(const Figures& f, double thresholdUs, const char* title)
{
    std::printf("%s\n", title);
    f.toCore.print("sent -> core read", thresholdUs);
    f.inCore.print("core processing", thresholdUs);
    f.toReader.print("published -> seen", thresholdUs);
    f.total.print("total", thresholdUs);
    std::printf("  frames missed by the reader: %llu, inconsistent stamps: %llu\n", static_cast<unsigned long long>(f.missed),
                static_cast<unsigned long long>(f.inconsistent));
    std::fflush(stdout);
}

}  // namespace

int main(int argc, char** argv)
{
    std::int64_t seconds = 0;
    int priority = 0;
    std::int64_t reportS = 0;
    double thresholdUs = 1000.0;
    if ((argc < 3) || (argc > 6) || !sdv::ui::parseInteger(std::string_view(argv[1]), seconds) || !sdv::ui::parseInteger(std::string_view(argv[2]), priority)
        || ((argc > 3) && !sdv::ui::parseInteger(std::string_view(argv[3]), reportS)) || ((argc > 4) && !sdv::ui::parseDouble(argv[4], thresholdUs))
        || ((argc > 5) && (std::string_view(argv[5]) != "guest")) || (seconds < 1) || (priority < 1) || (reportS < 0) || (thresholdUs < 1.0) || (thresholdUs > 19000.0)) {
        std::fprintf(stderr, "usage: latency_reader <seconds> <priority> [report_s [threshold_us [guest]]]\n");
        return 2;
    }
    const bool guestCore = (argc > 5);
    sdv::host::MappedRegion guestRegion;   // placement B: the slot lives in the guest's region
    const StateSlot* slot = nullptr;
    if (guestCore) {
        for (int tries = 0; !guestRegion.map(sdv::latency::hostRegionName(sdv::latency::kGuestStateRegion), sizeof(StateSlot), false, true); ++tries) {
            if (tries > 1200) {
                std::fprintf(stderr, "latency_reader: the guest's region does not exist\n");
                return 1;
            }
            usleep(100000);
        }
        slot = guestRegion.at<StateSlot>(0U);
    } else {
        slot = sdv::latency::mapShared<StateSlot>(sdv::latency::kStateName);
    }
    const InputTable* const table = sdv::latency::mapShared<InputTable>(sdv::latency::kInputName);
    if ((slot == nullptr) || (table == nullptr)) {
        std::fprintf(stderr, "latency_reader: cannot map the shared regions\n");
        return 1;
    }
    if (!sdv::latency::setRealtimePriority(priority)) {
        std::fprintf(stderr, "latency_reader: cannot set priority %d\n", priority);
        return 1;
    }

    static Figures figures;   // 640 kB of bins: static, because the main thread's stack of QNX is 512 kB
    const std::uint64_t perSecond = sdv::latency::cyclesPerSecond();
    const std::uint64_t startCycles = sdv::latency::cyclesNow();
    const std::uint64_t endCycles = startCycles + (static_cast<std::uint64_t>(seconds) * perSecond);
    std::uint64_t nextReportCycles = startCycles + (static_cast<std::uint64_t>(reportS) * perSecond);
    std::uint32_t lastSeen = 0U;
    bool haveLast = false;

    for (;;) {
        VehicleState state{};
        std::uint64_t arrivalCycles = 0U;
        std::uint64_t publishedCycles = 0U;
        if (readSlot(*slot, state, arrivalCycles, publishedCycles) && (!haveLast || (state.counter != lastSeen))) {
            const std::uint64_t seenCycles = sdv::latency::cyclesNow();
            if (guestCore) {   // the guest's stamps are in the guest's counter: bring them to the host's
                const std::int64_t offset = table->guestOffsetCycles.load(std::memory_order_acquire);
                arrivalCycles = static_cast<std::uint64_t>(static_cast<std::int64_t>(arrivalCycles) - offset);
                publishedCycles = static_cast<std::uint64_t>(static_cast<std::int64_t>(publishedCycles) - offset);
            }
            const sdv::latency::InputEntry& entry = table->entries[state.counter & (sdv::latency::kInputSlotCount - 1U)];
            const std::uint32_t runId = table->runId.load(std::memory_order_acquire);
            const bool current = (runId != 0U) && (state.counter != 0U) && (entry.runId == runId) && (entry.counter == state.counter)   // 0 = an empty slot or table
                                 && (publishedCycles >= table->startCycles.load(std::memory_order_relaxed));
            if (current) {
                if ((arrivalCycles < entry.sentCycles) || (publishedCycles < arrivalCycles) || (seenCycles < publishedCycles)) {
                    ++figures.inconsistent;
                } else {
                    figures.toCore.add(sdv::latency::cyclesToUs(arrivalCycles - entry.sentCycles), state.counter);
                    figures.inCore.add(sdv::latency::cyclesToUs(publishedCycles - arrivalCycles), state.counter);
                    figures.toReader.add(sdv::latency::cyclesToUs(seenCycles - publishedCycles), state.counter);
                    figures.total.add(sdv::latency::cyclesToUs(seenCycles - entry.sentCycles), state.counter);
                    if (haveLast && (state.counter > (lastSeen + 1U))) {
                        figures.missed += state.counter - lastSeen - 1U;
                    }
                    lastSeen = state.counter;
                    haveLast = true;
                }
            } else {
                lastSeen = state.counter;   // a state left by an earlier run: ignore it
                haveLast = false;
            }
        }
        const std::uint64_t nowCycles = sdv::latency::cyclesNow();
        if (nowCycles >= endCycles) {
            break;
        }
        if ((reportS > 0) && (nowCycles >= nextReportCycles)) {
            printFigures(figures, thresholdUs, "running figures");
            nextReportCycles += static_cast<std::uint64_t>(reportS) * perSecond;
        }
    }
    printFigures(figures, thresholdUs, "final figures");
    if (guestCore) {
        std::printf("  guest clock: offset %.1f us at the start, %.1f us at the end; uncertainty of each stamp about +-%.1f us\n",
                    sdv::latency::cyclesToUs(static_cast<std::uint64_t>(std::llabs(table->guestOffsetCycles.load()))) * (table->guestOffsetCycles.load() < 0 ? -1.0 : 1.0),
                    sdv::latency::cyclesToUs(static_cast<std::uint64_t>(std::llabs(table->guestOffsetEndCycles.load()))) * (table->guestOffsetEndCycles.load() < 0 ? -1.0 : 1.0),
                    sdv::latency::cyclesToUs(table->guestSyncRoundTripCycles.load()) / 2.0);
    }
    return 0;
}
