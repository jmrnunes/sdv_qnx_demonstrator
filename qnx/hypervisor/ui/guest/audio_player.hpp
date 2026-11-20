/* Guest side of the audio path (docs/studies/S11, S12; C++17). Reads a 16-bit PCM WAV file into memory and, in its own thread, writes it into
 * the shared audio ring (tests/shm_audio.h) for the host's audio_sink to play. The user interface tells it what the music application and the
 * knob say with set(). While not playing, the thread writes nothing. While playing it keeps about 90 ms queued: the host consumes at the rate
 * of the sound card, so the ring needs no clock of its own, and pause, stop and volume take effect within that time. The track loops at its end.
 * Writes to the ring go in blocks of 64 bytes at 64-byte positions, like the frame copy: the region is device memory in the guest. */
#ifndef SDV_GUEST_AUDIO_PLAYER_HPP
#define SDV_GUEST_AUDIO_PLAYER_HPP
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include "../../tests/shm_audio.h"

namespace sdv::guest {

class AudioPlayer {
public:
    AudioPlayer() = default;
    ~AudioPlayer();
    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;
    AudioPlayer(AudioPlayer&&) = delete;
    AudioPlayer& operator=(AudioPlayer&&) = delete;

    /* `ring` is the mapped audio region. Loads the track and starts the thread; false (with a message) if the track cannot be played. */
    bool start(shm_audio_ring* ring, const std::string& wavPath);

    /* From the user interface, every frame: whether the music plays, the knob's level (0..1) and the selected track. */
    void set(bool playing, double volume, int track) noexcept;

private:
    void run();
    bool loadWav(const std::string& path, std::uint32_t& rate, std::uint32_t& channels);

    shm_audio_ring* ring_{nullptr};
    std::vector<std::uint8_t> pcm_;
    std::size_t position_{0U};
    std::atomic<bool> playing_{false};
    std::atomic<int> volume_{50};
    std::atomic<int> track_{0};
    std::atomic<bool> stop_{false};
    int currentTrack_{0};
    std::thread thread_;
};

}  // namespace sdv::guest
#endif
