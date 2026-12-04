/* How the warning player gets the music lowered (docs/architecture/driver_warnings.md; C++17). A small shared object of the QNX host, not reachable from the
 * Linux guest: the player asks, the program that plays the guest's music (audio_sink.cpp) lowers it and says so. If that program says it is playing and neither
 * confirms in time nor shows that it is alive, the player ends it, so that it cannot mask a warning; the boot script starts it again. The rule is DuckWatch,
 * which has no operating system calls, so the laptop test uses it. */
#ifndef SDV_HOST_DUCK_CHANNEL_HPP
#define SDV_HOST_DUCK_CHANNEL_HPP
#include <atomic>
#include <cstdint>

namespace sdv::host {

constexpr const char* kDuckChannelName = "/sdv_duck";
constexpr std::uint32_t kDuckedPercent = 20U;       // of the music's amplitude while it is lowered
constexpr uint64_t kDuckConfirmMs = 200U;           // the music is to be confirmed low within this of being asked
constexpr uint64_t kSinkSilentMs = 500U;            // and the program playing it is to show that it is alive this often

/* All zero is the state of a new object: nothing asked, no music program. */
struct DuckChannel {
    std::atomic<std::uint32_t> lower{0U};      // player: 1 while the music is to be low
    std::atomic<std::uint32_t> lowered{0U};    // music program: 1 while it plays it low
    std::atomic<std::uint32_t> playing{0U};    // music program: 1 while it is playing
    std::atomic<std::uint32_t> beat{0U};       // music program: goes up while it runs
    std::atomic<std::uint32_t> pid{0U};        // music program
};

/* What the player has seen of the music program. */
struct SinkSeen {
    bool lowered = false;
    bool playing = false;
    std::uint32_t beat = 0U;
    std::uint32_t pid = 0U;
};

class DuckWatch {
public:
    /* The process to end now, or 0. `lower` is what the player asks. A process is named once. */
    std::uint32_t step(bool lower, const SinkSeen& sink, uint64_t nowMs) noexcept
    {
        if ((sink.beat != beat_) || (sink.pid != pid_)) {
            beat_ = sink.beat;
            pid_ = sink.pid;
            beatAtMs_ = nowMs;
        }
        if (!lower) {
            askedAtMs_ = 0U;
            return 0U;
        }
        askedAtMs_ = (askedAtMs_ == 0U) ? nowMs : askedAtMs_;
        const bool late = (nowMs - askedAtMs_) > kDuckConfirmMs;
        const bool silent = (nowMs - beatAtMs_) > kSinkSilentMs;
        if (!late || !sink.playing || (sink.lowered && !silent) || (sink.pid == 0U) || (sink.pid == ended_)) {
            return 0U;
        }
        ended_ = sink.pid;
        return sink.pid;
    }

private:
    std::uint32_t beat_ = 0U;
    std::uint32_t pid_ = 0U;
    uint64_t beatAtMs_ = 0U;
    uint64_t askedAtMs_ = 0U;
    std::uint32_t ended_ = 0U;
};

}  // namespace sdv::host
#endif
