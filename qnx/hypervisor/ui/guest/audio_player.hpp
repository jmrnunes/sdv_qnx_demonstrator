/* Guest side of the audio path (docs/studies/S11, S12; C++17). Opens a track (a WAV or an MP3 file, see pcm_source.hpp) and, in its own
 * thread, writes its 16-bit PCM into the shared audio ring (tests/shm_audio.h) for the host's audio_sink to play. The user interface tells it what the music application and the
 * knob say with set(). While not playing, the thread writes nothing. While playing it keeps about 90 ms queued: the host consumes at the rate
 * of the sound card, so the ring needs no clock of its own, and pause, stop and volume take effect within that time. The track loops at its end.
 * Writes to the ring go in blocks of 64 bytes at 64-byte positions, like the frame copy: the region is device memory in the guest.
 * Every block that is written is also analysed (spectrum.hpp) for the music application's visualiser. The sound is heard later than it is written
 * (what is queued in the ring, then the host's player and the sound server), so each analysis is stamped with the time it should be heard and
 * spectrum() hands out the one for the present moment. */
#ifndef SDV_GUEST_AUDIO_PLAYER_HPP
#define SDV_GUEST_AUDIO_PLAYER_HPP
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <deque>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

#include "../../tests/shm_audio.h"
#include "pcm_source.hpp"
#include "spectrum.hpp"

namespace sdv::guest {

class AudioPlayer {
public:
    AudioPlayer() = default;
    ~AudioPlayer();
    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;
    AudioPlayer(AudioPlayer&&) = delete;
    AudioPlayer& operator=(AudioPlayer&&) = delete;

    /* `ring` is the mapped audio region. Opens the track and starts the thread; false (with a message) if the track cannot be played. */
    bool start(shm_audio_ring* ring, const std::string& trackPath);

    /* From the user interface, every frame: whether the music plays, the knob's level (0..1) and the selected track. */
    void set(bool playing, double volume, int track) noexcept;

    /* What the music application shows about the track; valid after start() returned true. */
    const std::string& title() const noexcept { return source_->title(); }
    double seconds() const noexcept { return source_->seconds(); }
    std::string kind() const;   // for example "MP3, 44.1 kHz, stereo"

    /* The visualiser's levels for the present moment: all zero while the music does not play. `delayMs` is how long after being written the
     * sound is heard on top of what is queued in the ring (the host's player and the sound server); to be tuned by ear and eye. */
    ui::Spectrum spectrum(double delayMs);

private:
    void run();

    shm_audio_ring* ring_{nullptr};
    std::unique_ptr<PcmSource> source_;
    std::atomic<bool> playing_{false};
    std::atomic<int> volume_{50};
    std::atomic<int> track_{0};
    std::atomic<bool> stop_{false};
    int currentTrack_{0};
    std::thread thread_;

    struct Analysis {
        std::chrono::steady_clock::time_point audible;   // when the block that this describes is heard
        ui::Spectrum levels;
    };
    ui::SpectrumAnalyser analyser_;
    std::mutex analysisLock_;              // between the audio thread (pushes) and the user interface (reads)
    std::deque<Analysis> analyses_;
    ui::Spectrum shown_{};
};

}  // namespace sdv::guest
#endif
