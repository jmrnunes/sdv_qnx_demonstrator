/* `aplay` reading raw 16-bit PCM from this process through a pipe: how the host's programs reach the sound card, which io-snd shares among them
 * (docs/studies/S11; C++17, POSIX). */
#ifndef SDV_HOST_PCM_PLAYER_HPP
#define SDV_HOST_PCM_PLAYER_HPP
#include <sys/types.h>

#include <cstddef>
#include <cstdint>

namespace sdv::host {

class PcmPlayer {
public:
    struct Setup {
        std::uint32_t bufferUs = 200000U;
        std::uint32_t periodUs = 40000U;
        bool dropMessages = false;   // for a player that is fed now and then: aplay would report every pause as an underrun
        bool nonBlocking = false;    // writeSome() instead of write()
    };

    PcmPlayer() noexcept = default;
    ~PcmPlayer() { stop(); }
    PcmPlayer(const PcmPlayer&) = delete;
    PcmPlayer& operator=(const PcmPlayer&) = delete;
    PcmPlayer(PcmPlayer&&) = delete;
    PcmPlayer& operator=(PcmPlayer&&) = delete;

    bool running() const noexcept { return pid_ > 0; }
    bool start(std::uint32_t rate, std::uint32_t channels, const Setup& setup);
    /* Writes all of `bytes`, waiting as long as it takes; false if the player is gone. */
    bool write(const void* data, std::size_t bytes) noexcept;
    /* Writes what fits now: the number of bytes taken, or -1 if the player is gone. */
    long writeSome(const void* data, std::size_t bytes) noexcept;
    void stop() noexcept;

private:
    pid_t pid_{0};
    int fd_{-1};
};

}  // namespace sdv::host
#endif
