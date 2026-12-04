/* The warning player (docs/architecture/driver_warnings.md; C++17, QNX): follows what the safety core publishes (read-only) and sounds the driver warnings on the
 * host's sound card, whatever the Linux guest is doing. It asks the program that plays the guest's music to lower it while a warning sounds, and ends that
 * program if it does not (duck_channel.hpp). The sound card is shared by io-snd's mixer, so this program has a player of its own.
 *   warning_player
 * Logs each warning to its standard output. */
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <array>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <vector>

#include "driver_warnings.hpp"
#include "duck_shm.hpp"
#include "pcm_player.hpp"
#include "warning_sounds.hpp"

namespace {

using sdv::host::DuckChannel;
using sdv::host::PcmPlayer;
using sdv::host::Sound;

constexpr long kPeriodNs = 5000000L;
constexpr uint64_t kLookMs = 500U;        // how often a missing region is looked for
constexpr uint64_t kRetryMs = 2000U;      // and a player that could not be started is tried again
constexpr std::uint32_t kBufferUs = 120000U;
constexpr std::uint32_t kPeriodUs = 30000U;
constexpr std::size_t kTailSamples = (sdv::host::kSoundRate * sdv::host::kSoundChannels * 150U) / 1000U;   // silence after a sound, so that the card plays all of it
constexpr std::array<const char*, sdv::host::kSounds> kNames{{"beep-beep", "failure tone", "recovery tone", "ping"}};

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

const sdv::core::Region* mapCore() noexcept
{
    const int fd = shm_open(sdv::core::kRegionName, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &info) == 0) && (info.st_size >= static_cast<off_t>(sizeof(sdv::core::Region)))) {
        mapped = mmap(nullptr, sizeof(sdv::core::Region), PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    if (mapped == MAP_FAILED) {
        return nullptr;
    }
    const auto* const region = static_cast<const sdv::core::Region*>(mapped);
    if (!sdv::core::looksValid(*region)) {
        static_cast<void>(munmap(mapped, sizeof(sdv::core::Region)));
        return nullptr;
    }
    return region;
}

/* The sounds on their way to the player, written as it takes them, so that the loop never waits for the card. */
class Output {
public:
    Output()
    {
        for (std::size_t i = 0U; i < sdv::host::kSounds; ++i) {
            sounds_[i] = sdv::host::makeSound(static_cast<Sound>(i));
            sounds_[i].resize(sounds_[i].size() + kTailSamples, 0);
        }
    }

    void add(Sound sound)
    {
        const std::vector<std::int16_t>& samples = sounds_[static_cast<std::size_t>(sound)];
        if (pending_.size() > (4U * sdv::host::kSoundRate * sdv::host::kSoundChannels)) {   // the card has not taken anything for seconds
            pending_.clear();
            sent_ = 0U;
            player_.stop();
        }
        pending_.insert(pending_.end(), samples.begin(), samples.end());
    }

    void feed(uint64_t nowMs)
    {
        if (!player_.running()) {
            if (nowMs < nextStartMs_) {
                return;
            }
            nextStartMs_ = nowMs + kRetryMs;
            if (!player_.start(sdv::host::kSoundRate, sdv::host::kSoundChannels, PcmPlayer::Setup{kBufferUs, kPeriodUs, true, true})) {
                std::printf("warning_player: cannot start aplay\n");
                pending_.clear();
                sent_ = 0U;
                return;
            }
        }
        const std::size_t bytes = pending_.size() * sizeof(std::int16_t);
        if (sent_ >= bytes) {
            pending_.clear();
            sent_ = 0U;
            return;
        }
        const long taken = player_.writeSome(reinterpret_cast<const char*>(pending_.data()) + sent_, bytes - sent_);   // the samples as bytes
        if (taken < 0) {
            std::printf("warning_player: the player is gone\n");
            player_.stop();
            pending_.clear();
            sent_ = 0U;
            return;
        }
        sent_ += static_cast<std::size_t>(taken);
    }

private:
    std::array<std::vector<std::int16_t>, sdv::host::kSounds> sounds_{};
    std::vector<std::int16_t> pending_{};
    std::size_t sent_{0U};      // bytes of pending_ already written
    uint64_t nextStartMs_{0U};
    PcmPlayer player_{};
};

void lowerMusic(DuckChannel& channel, sdv::host::DuckWatch& watch, bool lower, uint64_t nowMs) noexcept
{
    channel.lower.store(lower ? 1U : 0U);
    const sdv::host::SinkSeen seen{channel.lowered.load() != 0U, channel.playing.load() != 0U, channel.beat.load(), channel.pid.load()};
    const std::uint32_t stuck = watch.step(lower, seen, nowMs);
    if (stuck != 0U) {
        std::printf("warning_player: the music was not lowered in time: ending its program (process %u)\n", static_cast<unsigned>(stuck));
        static_cast<void>(kill(static_cast<pid_t>(stuck), SIGKILL));
    }
}

}  // namespace

int main()
{
    static_cast<void>(std::signal(SIGPIPE, SIG_IGN));
    static_cast<void>(std::setvbuf(stdout, nullptr, _IOLBF, 0U));
    DuckChannel* const channel = sdv::host::openDuckChannel();
    if (channel == nullptr) {
        std::printf("warning_player: no channel to lower the music: the warnings sound over it\n");
    }
    const sdv::core::Region* region = nullptr;
    uint64_t nextLookMs = 0U;
    sdv::host::DriverWarnings rules;
    sdv::host::WarningVoice voice;
    sdv::host::DuckWatch watch;
    Output output;
    for (;;) {
        const uint64_t nowMs = monotonicMs();
        if ((region == nullptr) && (nowMs >= nextLookMs)) {
            nextLookMs = nowMs + kLookMs;
            region = mapCore();
            if (region != nullptr) {
                std::printf("warning_player: reading the region %s\n", sdv::core::kRegionName);
            }
        }
        if (region != nullptr) {
            const sdv::host::Warnings warnings = rules.step(sdv::host::readWarningInput(*region, nowMs), nowMs);
            const sdv::host::VoiceStep step = voice.step(warnings, nowMs);
            if (channel != nullptr) {
                lowerMusic(*channel, watch, step.lower, nowMs);
            }
            if (step.start) {
                output.add(step.sound);
                std::printf("warning_player: %llu ms %s\n", static_cast<unsigned long long>(nowMs), kNames[static_cast<std::size_t>(step.sound)]);
            }
            output.feed(nowMs);
        }
        const timespec pause{0, kPeriodNs};
        nanosleep(&pause, nullptr);
    }
}
