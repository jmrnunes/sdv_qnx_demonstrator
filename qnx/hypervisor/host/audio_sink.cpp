/* Host side of the guest's audio (docs/studies/S11, S12; C++17). Written for this project.
 *   audio_sink [region-name]        default QVMSHM-lxaudio, given without a slash
 * Waits for the region the Linux guest creates (tests/shm_audio.h), reads the PCM the guest queues, applies the knob's volume and pipes it to
 * `aplay`, which plays it through io-snd (the host owns the sound hardware; the guest has no audio device). The guest is not safety related,
 * so nothing in the region is trusted: the format, the counters and the volume are checked before every use, and this program never waits
 * for the guest: an empty ring is silence, a corrupt one is dropped. Warning sounds do not pass through here and are not affected by the
 * volume (design: docs/architecture/infotainment_design.md). While the warning player asks for it (duck_channel.hpp) the music is played low. */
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

#include "../tests/shm_audio.h"
#include "duck_shm.hpp"
#include "mapped_region.hpp"
#include "pcm_player.hpp"

namespace {

using sdv::host::DuckChannel;
using sdv::host::MappedRegion;
using sdv::host::PcmPlayer;
using sdv::host::RegionIdentity;

constexpr double kMostAheadS = 0.25;    // audio written ahead of the card at most: what the warning player asks (the music low) is heard this much later
constexpr std::size_t kChunk = 8192U;   // bytes taken from the ring per step, a multiple of every frame size we accept

double clock_s()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

class Sink {
public:
    Sink(std::string name, DuckChannel* duck) : name_(std::move(name)), duck_(duck)
    {
        if (duck_ != nullptr) {
            duck_->playing.store(0U);
            duck_->lowered.store(0U);
            duck_->pid.store(static_cast<std::uint32_t>(::getpid()));
        }
    }

    void run()
    {
        for (;;) {
            alive();
            if (!keepMapped()) {
                setPlaying(false);
                nap(500);
                continue;
            }
            shm_audio_ring* const r = ring_;
            report();
            if ((r->magic != SHM_AUDIO_MAGIC) || (r->cap != SHM_AUDIO_CAP)) {   // the guest has not (re)initialised it
                setPlaying(false);
                nap(200);
                continue;
            }
            const std::uint32_t rate = r->rate;
            const std::uint32_t channels = r->channels;
            rate_ = (rate != 0U) ? rate : 44100U;
            channels_ = (channels != 0U) ? channels : 2U;
            if ((rate < 8000U) || (rate > 96000U) || (channels < 1U) || (channels > 2U)) {   // a format we do not play
                setPlaying(false);
                nap(200);
                continue;
            }
            const std::uint64_t head = r->head;
            const std::uint64_t tail = r->tail;
            if (r->playing == 0U) {   // paused: drop whatever is queued
                r->tail = head;
                fresh_ = true;
                setPlaying(false);
                nap(20);
                continue;
            }
            if (!fresh_ && ((done_ - clock_s()) > kMostAheadS)) {   // enough is on its way: what is taken now would be lowered too late
                nap(5);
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
                duck(nullptr, 0U, 0U);   // nothing to add: what this program adds is as low as wished
                nap(5);
                continue;
            }
            if (!player_.running() || (rate != playerRate_) || (channels != playerChannels_)) {   // (re)start the player when needed
                if (!player_.start(rate, channels, PcmPlayer::Setup{})) {
                    std::cout << "audio_sink: cannot start aplay" << std::endl;
                    setPlaying(false);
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
    void alive() noexcept
    {
        if (duck_ != nullptr) {
            duck_->beat.fetch_add(1U);
        }
    }

    void setPlaying(bool playing) noexcept
    {
        if (duck_ != nullptr) {
            duck_->playing.store(playing ? 1U : 0U);
        }
    }

    /* Applies the warning player's wish to a chunk of `frames` frames, moving from the present level to the wished one across it so that it does not click. */
    void duck(std::int16_t* samples, std::size_t frames, std::size_t channels) noexcept   // no frames: only says so
    {
        const bool wished = (duck_ != nullptr) && (duck_->lower.load() != 0U);
        const std::int64_t target = wished ? ((65536 * static_cast<std::int64_t>(sdv::host::kDuckedPercent)) / 100) : 65536;
        const std::int64_t from = level_;
        for (std::size_t frame = 0U; frame < frames; ++frame) {
            const std::int64_t gain = from + (((target - from) * static_cast<std::int64_t>(frame + 1U)) / static_cast<std::int64_t>(frames));
            for (std::size_t channel = 0U; channel < channels; ++channel) {
                std::int16_t& sample = samples[(frame * channels) + channel];
                sample = static_cast<std::int16_t>((static_cast<std::int64_t>(sample) * gain) >> 16);
            }
        }
        level_ = target;
        if (duck_ != nullptr) {
            duck_->lowered.store(wished ? 1U : 0U);
        }
    }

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
                          << ", least queued " << std::setprecision(0) << ((minAhead_ < 1e8) ? (1000.0 * minAhead_) : 0.0) << " ms, most " << (1000.0 * maxAhead_) << " ms" << std::endl;
            }
            maxAhead_ = 0.0;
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
        duck(samples.data(), n / frame, frame / 2U);
        setPlaying(true);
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
            maxAhead_ = std::max(maxAhead_, queued);
        }
        done_ += static_cast<double>(n) / (static_cast<double>(frame) * static_cast<double>(rate));
        r.tail = tail + n;
        statBytes_ += n;
        if (!player_.write(samples.data(), n)) {
            std::cout << "audio_sink: player closed, restarting it" << std::endl;
            player_.stop();
            setPlaying(false);
            nap(1000);
        }
    }

    std::string name_;
    MappedRegion region_;
    shm_audio_ring* ring_{nullptr};
    double checked_{0.0};
    PcmPlayer player_;
    DuckChannel* duck_;
    std::int64_t level_{65536};   // the present gain of the ducking
    double maxAhead_{0.0};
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
    Sink sink((argc > 1) ? argv[1] : "QVMSHM-lxaudio", sdv::host::openDuckChannel());
    sink.run();
    return 0;
}
