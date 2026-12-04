/* See warning_sounds.hpp. */
#include "warning_sounds.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace sdv::host {

namespace {

constexpr float kTwoPi = 6.2831853F;
constexpr std::uint32_t kFadeInMs = 8U;   // so that a note does not click

/* A part of a sound: a note, or silence (0 Hz). The weights of the fundamental and the second, third and fifth harmonics give its colour. */
struct Part {
    float hz;
    std::uint32_t ms;
    float level;                      // of full scale
    std::array<float, 4> harmonics;   // 1st, 2nd, 3rd, 5th
    std::uint32_t fadeOutMs;
};

constexpr std::array<float, 4> kPure{{1.0F, 0.0F, 0.0F, 0.0F}};
constexpr std::array<float, 4> kHarsh{{1.0F, 0.0F, 0.333F, 0.2F}};
constexpr std::array<float, 4> kSoft{{1.0F, 0.25F, 0.0F, 0.0F}};

std::vector<Part> partsOf(Sound sound)
{
    switch (sound) {
        case Sound::Beep:
            return {{880.0F, 120U, 0.55F, kPure, 8U}, {0.0F, 120U, 0.0F, kPure, 0U}, {880.0F, 120U, 0.55F, kPure, 8U}};
        case Sound::Failure:
            return {{330.0F, 250U, 0.50F, kHarsh, 40U}, {220.0F, 450U, 0.50F, kHarsh, 40U}};
        case Sound::Recovery:
            return {{220.0F, 200U, 0.45F, kSoft, 60U}, {330.0F, 450U, 0.45F, kSoft, 60U}};
        case Sound::Ping:
            return {{880.0F, 120U, 0.50F, kPure, 20U}, {1175.0F, 120U, 0.50F, kPure, 20U}};
    }
    return {};
}

}  // namespace

std::vector<std::int16_t> makeSound(Sound sound)
{
    std::vector<std::int16_t> samples;
    for (const Part& part : partsOf(sound)) {
        const std::uint32_t frames = (kSoundRate * part.ms) / 1000U;
        const std::uint32_t in = (kSoundRate * kFadeInMs) / 1000U;
        const std::uint32_t out = (kSoundRate * part.fadeOutMs) / 1000U;
        const float weight = part.harmonics[0] + part.harmonics[1] + part.harmonics[2] + part.harmonics[3];
        for (std::uint32_t i = 0U; i < frames; ++i) {
            const float rise = (i < in) ? (static_cast<float>(i) / static_cast<float>(in)) : 1.0F;
            const std::uint32_t left = frames - 1U - i;
            const float fall = (left < out) ? (static_cast<float>(left) / static_cast<float>(out)) : 1.0F;
            const float phase = kTwoPi * part.hz * static_cast<float>(i) / static_cast<float>(kSoundRate);
            const float wave = ((part.harmonics[0] * std::sin(phase)) + (part.harmonics[1] * std::sin(2.0F * phase)) + (part.harmonics[2] * std::sin(3.0F * phase)) +
                                (part.harmonics[3] * std::sin(5.0F * phase))) / weight;
            const auto value = static_cast<std::int16_t>(wave * part.level * std::min(rise, fall) * 32767.0F);
            for (std::uint32_t channel = 0U; channel < kSoundChannels; ++channel) {
                samples.push_back(value);
            }
        }
    }
    return samples;
}

uint64_t soundMs(Sound sound) noexcept
{
    switch (sound) {
        case Sound::Beep:
            return 360U;
        case Sound::Failure:
            return 700U;
        case Sound::Recovery:
            return 650U;
        case Sound::Ping:
            return 240U;
    }
    return 0U;
}

VoiceStep WarningVoice::step(const Warnings& warnings, uint64_t nowMs) noexcept
{
    VoiceStep out;
    const auto start = [this, &out, nowMs](Sound sound) {
        out.start = true;
        out.sound = sound;
        soundingUntilMs_ = nowMs + soundMs(sound);
        lowUntilMs_ = std::max(lowUntilMs_, soundingUntilMs_ + kRaiseAfterMs);
    };

    if (warnings.tone != Tone::None) {
        toneWaiting_ = true;
        tone_ = (warnings.tone == Tone::Failure) ? Sound::Failure : Sound::Recovery;
        toneAtMs_ = nowMs + kLowerFirstMs;
    }
    if (warnings.dataLost && !lost_) {
        pingAtMs_ = nowMs + kLowerFirstMs;
        toneWaiting_ = false;
    }
    lost_ = warnings.dataLost;

    const uint64_t period = (lost_ || (warnings.beeps == Beeps::None)) ? 0U : ((warnings.beeps == Beeps::Braking) ? kBrakeBeepPeriodMs : kWarnBeepPeriodMs);
    if (period != beepPeriodMs_) {
        beepPeriodMs_ = period;
        // the first beep falls on the next multiple of the period that leaves the music time to go down
        beepSlot_ = (period != 0U) ? ((nowMs + kLowerFirstMs) / period) : 0U;
    }

    const bool free = nowMs >= soundingUntilMs_;
    if (lost_ && free && (nowMs >= pingAtMs_)) {
        start(Sound::Ping);
        pingAtMs_ = nowMs + kPingPeriodMs;
    } else if ((period != 0U) && ((nowMs / period) > beepSlot_)) {
        beepSlot_ = nowMs / period;
        start(Sound::Beep);   // on the grid, over whatever else is sounding: the telltale blinks with it
    } else if (toneWaiting_ && free && (nowMs >= toneAtMs_)) {
        toneWaiting_ = false;
        start(tone_);
    }

    const bool pingSoon = lost_ && ((nowMs + kLowerFirstMs) >= pingAtMs_);
    out.lower = (period != 0U) || toneWaiting_ || pingSoon || (nowMs < lowUntilMs_);
    return out;
}

}  // namespace sdv::host
