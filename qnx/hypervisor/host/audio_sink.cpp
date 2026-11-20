/* Host side of the guest's audio (docs/studies/S11, S12; C++17). Written for this project.
 *   audio_sink [region-name]        default QVMSHM-lxaudio, given without a slash
 * Waits for the region the Linux guest creates (tests/shm_audio.h), reads the PCM the guest queues, applies the knob's volume and pipes it to
 * `aplay`, which plays it through io-snd (the host owns the sound hardware; the guest has no audio device). The guest is not safety related,
 * so nothing in the region is trusted: the format, the counters and the volume are checked before every use, and this program never waits
 * for the guest: an empty ring is silence, a corrupt one is dropped. Warning sounds do not pass through here and are not affected by the
 * volume (design: docs/architecture/infotainment_design.md). */
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "../tests/shm_audio.h"
#include "mapped_region.hpp"

extern char** environ;

namespace {

using sdv::host::MappedRegion;
using sdv::host::RegionIdentity;

constexpr std::size_t kChunk = 8192U;   // bytes taken from the ring per step, a multiple of every frame size we accept

double clock_s()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

/* `aplay` reading raw PCM on its standard input. */
class Player {
public:
    Player() noexcept = default;
    ~Player() { stop(); }
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;
    Player(Player&&) = delete;
    Player& operator=(Player&&) = delete;

    bool running() const noexcept { return pid_ > 0; }

    bool start(std::uint32_t rate, std::uint32_t channels)
    {
        stop();
        std::array<int, 2> fds{{-1, -1}};
        if (::pipe(fds.data()) != 0) {
            return false;
        }
        posix_spawn_file_actions_t actions;
        static_cast<void>(::posix_spawn_file_actions_init(&actions));
        static_cast<void>(::posix_spawn_file_actions_adddup2(&actions, fds[0], STDIN_FILENO));
        static_cast<void>(::posix_spawn_file_actions_addclose(&actions, fds[0]));
        static_cast<void>(::posix_spawn_file_actions_addclose(&actions, fds[1]));
        const std::string rateText = std::to_string(rate);
        const std::string channelText = std::to_string(channels);
        std::vector<const char*> args{"aplay", "-q", "-t", "raw", "-f", "S16_LE", "-r", rateText.c_str(), "-c", channelText.c_str(),
                                      "--buffer-time=200000", "--period-time=40000", "-", nullptr};
        pid_t pid = 0;
        const int rc = ::posix_spawnp(&pid, "aplay", &actions, nullptr, const_cast<char* const*>(args.data()), environ);   // argv is not const in the C interface
        static_cast<void>(::posix_spawn_file_actions_destroy(&actions));
        static_cast<void>(::close(fds[0]));
        if (rc != 0) {
            static_cast<void>(::close(fds[1]));
            return false;
        }
        pid_ = pid;
        fd_ = fds[1];
        return true;
    }

    /* Write all of `bytes`; false if the player is gone. */
    bool write(const void* data, std::size_t bytes)
    {
        const char* p = static_cast<const char*>(data);
        std::size_t left = bytes;
        while (left > 0U) {
            const ssize_t n = ::write(fd_, p, left);
            if (n < 0) {
                if (errno == EINTR) {
                    continue;
                }
                return false;
            }
            p += n;
            left -= static_cast<std::size_t>(n);
        }
        return true;
    }

    void stop() noexcept
    {
        if (fd_ >= 0) {
            static_cast<void>(::close(fd_));
            fd_ = -1;
        }
        if (pid_ > 0) {
            int status = 0;
            static_cast<void>(::waitpid(pid_, &status, 0));
            pid_ = 0;
        }
    }

private:
    pid_t pid_{0};
    int fd_{-1};
};

class Sink {
public:
    explicit Sink(std::string name) : name_(std::move(name)) {}

    void run()
    {
        for (;;) {
            if (!keepMapped()) {
                nap(500);
                continue;
            }
            shm_audio_ring* const r = ring_;
            report();
            if ((r->magic != SHM_AUDIO_MAGIC) || (r->cap != SHM_AUDIO_CAP)) {   // the guest has not (re)initialised it
                nap(200);
                continue;
            }
            const std::uint32_t rate = r->rate;
            const std::uint32_t channels = r->channels;
            rate_ = (rate != 0U) ? rate : 44100U;
            channels_ = (channels != 0U) ? channels : 2U;
            if ((rate < 8000U) || (rate > 96000U) || (channels < 1U) || (channels > 2U)) {   // a format we do not play
                nap(200);
                continue;
            }
            const std::uint64_t head = r->head;
            const std::uint64_t tail = r->tail;
            if (r->playing == 0U) {   // paused: drop whatever is queued
                r->tail = head;
                fresh_ = true;
                nap(20);
                continue;
            }
            const std::uint64_t available = head - tail;
            if (available > SHM_AUDIO_CAP) {
                r->tail = head;
                std::cout << "audio_sink: counters out of range, ring dropped" << std::endl;
                continue;
            }
            const std::size_t frame = 2U * channels;
            std::size_t n = std::min(static_cast<std::size_t>(available), kChunk);
            n -= n % frame;
            if (n == 0U) {
                nap(5);
                continue;
            }
            if (!player_.running() || (rate != playerRate_) || (channels != playerChannels_)) {   // (re)start the player when needed
                if (!player_.start(rate, channels)) {
                    std::cout << "audio_sink: cannot start aplay" << std::endl;
                    nap(1000);
                    continue;
                }
                playerRate_ = rate;
                playerChannels_ = channels;
                std::cout << "audio_sink: playing " << rate << " Hz, " << channels << " channels" << std::endl;
            }
            forward(*r, tail, n, frame, rate);
        }
    }

private:
    /* Once a second: has the guest made a new region (it was restarted)? Then map that one. */
    bool keepMapped()
    {
        const double t = clock_s();
        if (!region_.valid() || ((t - checked_) >= 1.0)) {
            checked_ = t;
            RegionIdentity now{};
            if (MappedRegion::peek(name_, sizeof(shm_audio_ring), now) && (!region_.valid() || (now != region_.identity()))) {
                if (region_.map(name_, sizeof(shm_audio_ring), true, true)) {   // uncached: the guest writes through a device mapping
                    ring_ = region_.at<shm_audio_ring>(0U);
                    std::cout << "audio_sink: region " << name_ << " mapped" << std::endl;
                }
            }
        }
        return region_.valid();
    }

    /* One line every 10 s while something is playing: audio played, gaps so far, least data queued at a write. */
    void report()
    {
        if ((clock_s() - statTime_) >= 10.0) {
            if (statBytes_ != 0U) {
                std::cout << "audio_sink: " << std::fixed << std::setprecision(1) << (static_cast<double>(statBytes_) / (2.0 * channels_ * rate_)) << " s of audio in 10 s, gaps so far " << gaps_
                          << ", least queued " << std::setprecision(0) << ((minAhead_ < 1e8) ? (1000.0 * minAhead_) : 0.0) << " ms" << std::endl;
            }
            statTime_ = clock_s();
            statBytes_ = 0U;
        }
    }

    /* Take n bytes from the ring, apply the volume and give them to the player. */
    void forward(shm_audio_ring& r, std::uint64_t tail, std::size_t n, std::size_t frame, std::uint32_t rate)
    {
        std::array<std::uint8_t, kChunk> raw{};
        for (std::size_t i = 0U; i < n; ++i) {
            raw[i] = r.pcm[(tail + i) % SHM_AUDIO_CAP];   // byte reads from the uncached mapping, one pass
        }
        const std::uint32_t volume = r.volume;   // read once: the guest may change it at any time
        const std::uint32_t v = std::min<std::uint32_t>(volume, 100U);
        const std::int64_t gain = static_cast<std::int64_t>((v * v * 65536U) / 10000U);   // 0..65536, a squared curve: closer to how loudness is heard than linear
        std::array<std::int16_t, kChunk / 2U> samples{};
        std::memcpy(samples.data(), raw.data(), n);
        for (std::size_t i = 0U; i < (n / 2U); ++i) {
            samples[i] = static_cast<std::int16_t>((static_cast<std::int64_t>(samples[i]) * gain) >> 16);
        }
        /* A gap is audible when the sound card has played everything written and the next data is late; it is not a gap right after a
         * pause or at the start. `done_` is the time at which what has been written so far will have been played. */
        const double t0 = clock_s();
        const double ahead = done_ - t0;   // seconds of audio still queued in the player (negative: the card ran dry)
        if (fresh_) {
            fresh_ = false;
            done_ = t0;
            minAhead_ = 1e9;
        } else {
            double queued = ahead;
            if (ahead < 0.0) {
                ++gaps_;
                r.underruns = gaps_;
                std::cout << "audio_sink: gap, the card ran dry " << std::fixed << std::setprecision(0) << (-1000.0 * ahead) << " ms before the next data" << std::endl;
                done_ = t0;
                queued = 0.0;
            }
            minAhead_ = std::min(minAhead_, queued);
        }
        done_ += static_cast<double>(n) / (static_cast<double>(frame) * static_cast<double>(rate));
        r.tail = tail + n;
        statBytes_ += n;
        if (!player_.write(samples.data(), n)) {
            std::cout << "audio_sink: player closed, restarting it" << std::endl;
            player_.stop();
            nap(1000);
        }
    }

    std::string name_;
    MappedRegion region_;
    shm_audio_ring* ring_{nullptr};
    double checked_{0.0};
    Player player_;
    std::uint32_t playerRate_{0U};
    std::uint32_t playerChannels_{0U};
    std::uint32_t rate_{44100U};
    std::uint32_t channels_{2U};
    double done_{0.0};
    double minAhead_{1e9};
    double statTime_{clock_s()};
    std::uint64_t statBytes_{0U};
    std::uint32_t gaps_{0U};
    bool fresh_{true};
};

}  // namespace

int main(int argc, char** argv)
{
    static_cast<void>(std::signal(SIGPIPE, SIG_IGN));
    Sink sink((argc > 1) ? argv[1] : "QVMSHM-lxaudio");
    sink.run();
    return 0;
}
