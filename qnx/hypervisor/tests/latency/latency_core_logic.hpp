/* The receiving logic of the safety core, reduced to what the timing needs (docs/studies/S14; C++17). It is NOT the safety core. The same class runs
 * in the QNX host (latency_core) and in the QNX guest (latency_core_guest), so that the two placements are measured with the same code:
 * bytes go through the shared link decoder (the one the ESP32s run), a frame passes the first checks (unit, type, length, counter) and its state is
 * published into the slot, as the single writer, with the time the bytes arrived and the time of the write. */
#ifndef SDV_LATENCY_CORE_LOGIC_HPP
#define SDV_LATENCY_CORE_LOGIC_HPP
#include <cstdint>
#include <cstdio>

#include "frame.hpp"
#include "latency_common.hpp"

namespace sdv::latency {

class CoreLogic {
public:
    explicit CoreLogic(StateSlot& slot) noexcept : slot_(slot) {}

    /* One byte of the stream. `arrivalCycles` is the time the read that delivered it returned. */
    void feed(std::uint8_t uncheckedByte, std::uint64_t arrivalCycles) noexcept
    {
        ++bytes_;
        sdv::link::Frame frame;
        const sdv::link::FeedResult result = decoder_.feed(uncheckedByte, frame);
        if (result == sdv::link::FeedResult::Rejected) {
            ++rejected_;
        } else if (result == sdv::link::FeedResult::Frame) {
            accept(frame, arrivalCycles);
        }
    }

    void print() const noexcept
    {
        std::printf("latency_core: %llu bytes, %llu published, %llu gaps, %llu repeated, %llu rejected, %llu unexpected\n",
                    static_cast<unsigned long long>(bytes_), static_cast<unsigned long long>(published_), static_cast<unsigned long long>(gaps_),
                    static_cast<unsigned long long>(repeated_), static_cast<unsigned long long>(rejected_),
                    static_cast<unsigned long long>(unexpected_));
    }

private:
    void accept(const sdv::link::Frame& frame, std::uint64_t arrivalCycles) noexcept
    {
        if ((frame.unit != 1U) || (frame.type != 1U) || (frame.length != 11U)) {
            ++unexpected_;
            return;
        }
        if (haveLast_ && (frame.counter <= lastCounter_)) {
            ++repeated_;
            return;
        }
        if (haveLast_ && (frame.counter > (lastCounter_ + 1U))) {
            gaps_ += frame.counter - lastCounter_ - 1U;
        }
        lastCounter_ = frame.counter;
        haveLast_ = true;
        publish(frame, arrivalCycles);
        ++published_;
    }

    /* The single writer: makes the sequence odd, writes, makes it even. */
    void publish(const sdv::link::Frame& frame, std::uint64_t arrivalCycles) noexcept
    {
        const std::uint32_t before = slot_.sequence.load(std::memory_order_relaxed);
        slot_.sequence.store(before + 1U, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        slot_.state.counter = frame.counter;
        slot_.state.timestampMs = frame.timestampMs;
        for (std::size_t corner = 0U; corner < 4U; ++corner) {
            slot_.state.cornerMm[corner] = sdv::link::getLe16(&frame.payload[corner * 2U]);
        }
        slot_.state.speedMmPerS = sdv::link::getLe16(&frame.payload[8]);
        slot_.state.flags = frame.payload[10];
        slot_.arrivalCycles = arrivalCycles;
        slot_.publishedCycles = cyclesNow();
        slot_.sequence.store(before + 2U, std::memory_order_release);
    }

    StateSlot& slot_;
    sdv::link::StreamDecoder decoder_{};
    std::uint32_t lastCounter_{0U};
    bool haveLast_{false};
    std::uint64_t bytes_{0U};
    std::uint64_t published_{0U};
    std::uint64_t unexpected_{0U};
    std::uint64_t gaps_{0U};
    std::uint64_t repeated_{0U};
    std::uint64_t rejected_{0U};
};

}  // namespace sdv::latency
#endif
