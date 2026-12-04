/* The warning sounds (docs/architecture/driver_warnings.md; C++17, no operating system calls, so the laptop test uses it): made here from sine waves, so that
 * there is no sound file, and when each is due. 44.1 kHz, 16 bit, two channels.
 *
 * WarningVoice turns the rules' output into sound: it says when the other sound on the output (the music) is to be lowered, and starts each warning a little
 * after that, so that the music is down when it sounds. */
#ifndef SDV_HOST_WARNING_SOUNDS_HPP
#define SDV_HOST_WARNING_SOUNDS_HPP
#include <cstddef>
#include <cstdint>
#include <vector>

#include "driver_warnings.hpp"

namespace sdv::host {

constexpr std::uint32_t kSoundRate = 44100U;
constexpr std::uint32_t kSoundChannels = 2U;

constexpr uint64_t kPingPeriodMs = 3000U;   // while the vehicle's data are lost
constexpr uint64_t kLowerFirstMs = 400U;    // the music is asked down this long before a warning that was not expected: its queued audio plays out first
constexpr uint64_t kRaiseAfterMs = 300U;    // and stays down this long after the last one

enum class Sound : std::uint8_t {
    Beep,       // two short pulses at 880 Hz
    Failure,    // two falling notes, 330 and 220 Hz, with a harsher tone
    Recovery,   // two rising notes, 220 and 330 Hz, soft
    Ping,       // two short notes, 880 and 1175 Hz
};
constexpr std::size_t kSounds = 4U;

/* The samples of a sound, channels interleaved. */
std::vector<std::int16_t> makeSound(Sound sound);
uint64_t soundMs(Sound sound) noexcept;

struct VoiceStep {
    bool lower = false;      // the music is to be low now
    bool start = false;      // `sound` starts now
    Sound sound = Sound::Beep;
};

class WarningVoice {
public:
    /* Call every few milliseconds, with the rules' answer for `nowMs` (the host's monotonic clock: the beeps start on whole multiples of their period, with
     * the telltale's blink). A lost link comes before the beeps; a tone waits for a sound that is under way. */
    VoiceStep step(const Warnings& warnings, uint64_t nowMs) noexcept;

private:
    bool toneWaiting_ = false;
    Sound tone_ = Sound::Failure;
    uint64_t toneAtMs_ = 0U;       // not before this
    bool lost_ = false;
    uint64_t pingAtMs_ = 0U;       // the next one
    uint64_t beepPeriodMs_ = 0U;
    uint64_t beepSlot_ = 0U;       // the multiple of the period of the last beep
    uint64_t soundingUntilMs_ = 0U;
    uint64_t lowUntilMs_ = 0U;
};

}  // namespace sdv::host
#endif
