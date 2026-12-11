/* What a board hears on the radio, counted for the measurements of the link (docs/studies/S17_trio_redo.md). C++17, no operating system, no heap, so the
 * firmware and the laptop test use the same code. Times are the receiver's own, in microseconds (they wrap after about 71 minutes; only differences are used).
 *
 * Per sender (unit): frames heard, frames missing (gaps in the sender's counter), restarts (the counter went back), the longest silence and how many silences were
 * longer than kLongSilenceUs.
 *
 * Relay latency, on one clock: the vehicle hears the remote directly and also the gateway's drive command made from that same remote frame (failsafe), so the time
 * from the one to the other is the relay's whole delay (gateway receive, decision and send, and its second trip through the air) with no clocks to line up.
 * A command is paired with the latest remote frame not yet paired; a remote frame that gets no command before the next one is counted as unpaired. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace sdv::esp32 {

class LinkStats {
public:
    static constexpr size_t kUnits = 4;                       // 0 gateway, 1 vehicle, 2 remote, 3 core (or the gateway's failsafe)
    static constexpr uint32_t kLongSilenceUs = 500000;        // the vehicle's own no-command limit
    static constexpr size_t kLatencyBins = 200;               // 0.25 ms each: up to 50 ms; longer goes in the last bin
    static constexpr uint32_t kBinUs = 250;

    struct Unit {
        uint32_t heard = 0;
        uint32_t missing = 0;
        uint32_t restarts = 0;
        uint32_t longestSilenceUs = 0;
        uint32_t longSilences = 0;
        uint32_t lastCounter = 0;
        uint32_t lastAtUs = 0;
    };

    struct Latency {
        uint32_t count = 0;
        uint32_t unpaired = 0;    // remote frames with no command before the next one
        uint32_t medianUs = 0;    // to the bin's upper edge
        uint32_t p99Us = 0;
        uint32_t maxUs = 0;
    };

    /* A frame that passed the checks, from `unit`, with its counter, heard at `atUs`. Units out of range are ignored. */
    void heard(uint8_t unit, uint32_t counter, uint32_t atUs);
    /* The two ends of the relay latency. */
    void remoteFrame(uint32_t atUs);
    void relayedCommand(uint32_t atUs);

    const Unit& unit(uint8_t index) const { return units_[index % kUnits]; }
    Latency latency() const;

    /* Starts a new window for the longest silence and the latency (the totals keep counting). */
    void newWindow();

private:
    std::array<Unit, kUnits> units_{};
    std::array<uint32_t, kLatencyBins> bins_{};
    uint32_t latencyCount_ = 0;
    uint32_t latencyMaxUs_ = 0;
    uint32_t unpaired_ = 0;
    uint32_t pendingRemoteUs_ = 0;
    bool pending_ = false;
};

}  // namespace sdv::esp32
