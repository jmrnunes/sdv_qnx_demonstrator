/* Feeder of the end-to-end latency measurement (docs/studies/S14; C++17). Stands for the gateway's USB driver: sends dummy vehicle-state frames
 * (type 1 of docs/architecture/link_frame.md) as wire bytes on its standard output, at a fixed rate, and writes the cycle count of every send
 * into the shared table, so that the reader can tell how long each frame took. Run it as `latency_feeder ... | latency_core ...`.
 *   latency_feeder <rate_hz> <seconds> <priority> */
#include <time.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include "../../ui/common/parse.hpp"
#include "frame.hpp"
#include "latency_common.hpp"

namespace {

using sdv::latency::InputTable;
constexpr std::int64_t kNsPerS = 1000000000;

std::int64_t nowNs() noexcept
{
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (static_cast<std::int64_t>(t.tv_sec) * kNsPerS) + t.tv_nsec;
}

/* The dummy vehicle state of a frame: distances and speed that change with the counter, so that a wrong frame would show. */
sdv::link::Frame makeFrame(std::uint32_t counter, std::uint32_t timestampMs)
{
    sdv::link::Frame frame;
    frame.unit = 1U;
    frame.type = 1U;
    frame.channel = sdv::link::Channel::Data;
    frame.counter = counter;
    frame.timestampMs = timestampMs;
    frame.length = 11U;
    for (std::size_t corner = 0U; corner < 4U; ++corner) {
        sdv::link::putLe16(&frame.payload[corner * 2U], static_cast<std::uint16_t>(300U + ((counter + (corner * 50U)) % 1500U)));
    }
    sdv::link::putLe16(&frame.payload[8], static_cast<std::uint16_t>((counter % 2000U) + 100U));
    frame.payload[10] = 0U;
    return frame;
}

/* write() until everything is out. False on an error. */
bool writeAll(const std::uint8_t* bytes, std::size_t size)
{
    std::size_t done = 0U;
    while (done < size) {
        const ssize_t n = write(STDOUT_FILENO, bytes + done, size - done);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        done += static_cast<std::size_t>(n);
    }
    return true;
}

}  // namespace

int main(int argc, char** argv)
{
    std::int64_t rateHz = 0;
    std::int64_t seconds = 0;
    int priority = 0;
    if ((argc != 4) || !sdv::ui::parseInteger(std::string_view(argv[1]), rateHz) || !sdv::ui::parseInteger(std::string_view(argv[2]), seconds)
        || !sdv::ui::parseInteger(std::string_view(argv[3]), priority) || (rateHz < 1) || (rateHz > 1000) || (seconds < 1) || (priority < 1)) {
        std::fprintf(stderr, "usage: latency_feeder <rate_hz 1..1000> <seconds> <priority>\n");
        return 2;
    }
    InputTable* const table = sdv::latency::mapShared<InputTable>(sdv::latency::kInputName);
    if (table == nullptr) {
        std::fprintf(stderr, "latency_feeder: cannot map the shared table\n");
        return 1;
    }
    if (!sdv::latency::setRealtimePriority(priority)) {
        std::fprintf(stderr, "latency_feeder: cannot set priority %d\n", priority);
        return 1;
    }

    const std::uint32_t runId = static_cast<std::uint32_t>(sdv::latency::cyclesNow() | 1U);   // never 0
    table->startCycles.store(sdv::latency::cyclesNow(), std::memory_order_relaxed);
    table->runId.store(runId, std::memory_order_release);

    const std::int64_t periodNs = kNsPerS / rateHz;
    const std::int64_t startNs = nowNs() + (10 * periodNs);
    const std::int64_t endNs = startNs + (seconds * kNsPerS);
    std::int64_t targetNs = startNs;
    std::uint32_t counter = 1U;
    std::uint64_t slowWrites = 0U;
    std::array<std::uint8_t, sdv::link::kMaxWireSize> wire{};

    while (targetNs < endNs) {
        const timespec target{static_cast<time_t>(targetNs / kNsPerS), static_cast<long>(targetNs % kNsPerS)};
        if (clock_nanosleep(CLOCK_MONOTONIC, static_cast<int>(TIMER_ABSTIME), &target, nullptr) != 0) {
            continue;   // interrupted: sleep again
        }
        const std::uint32_t timestampMs = static_cast<std::uint32_t>(targetNs / 1000000);
        const std::size_t size = sdv::link::encodeWire(makeFrame(counter, timestampMs), wire.data(), wire.size());
        sdv::latency::InputEntry& entry = table->entries[counter & (sdv::latency::kInputSlotCount - 1U)];
        entry.counter = counter;
        entry.runId = runId;
        entry.sentCycles = sdv::latency::cyclesNow();   // as late as possible: right before the send
        if (!writeAll(wire.data(), size)) {
            std::fprintf(stderr, "latency_feeder: write failed (the core has gone)\n");
            return 1;
        }
        if (sdv::latency::cyclesToUs(sdv::latency::cyclesNow() - entry.sentCycles) > 1000.0) {
            ++slowWrites;   // the pipe was full or the core was slow to take the bytes
        }
        ++counter;
        targetNs += periodNs;
    }
    std::fprintf(stderr, "latency_feeder: sent %u frames at %lld Hz, %llu writes took more than 1 ms, run id %u\n", counter - 1U,
                 static_cast<long long>(rateHz), static_cast<unsigned long long>(slowWrites), runId);
    return 0;
}
