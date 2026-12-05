/* Native test of the driver warnings (run on the laptop; C++17): the rules, the sounds and when they are due, and the rule that keeps the music out of their way
 * (docs/architecture/driver_warnings.md).   warning_selftest [directory]   writes each sound into the directory as raw 16-bit 44.1 kHz stereo, to listen to */
#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

#include "driver_warnings.hpp"
#include "duck_channel.hpp"
#include "warning_sounds.hpp"

namespace {

using namespace sdv::host;

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << "\n";
    failures += ok ? 0 : 1;
}

WarningInput moving()
{
    WarningInput in;
    in.linkOk = true;
    in.haveReport = true;
    in.speedKmh = 50.0F;
    return in;
}

/* Runs the rules from `fromMs` to `toMs` in steps of 20 ms; counts the tones and remembers the last answer. */
struct Run {
    DriverWarnings rules{};
    Warnings last{};
    int falling = 0;
    int rising = 0;
    void until(const WarningInput& in, uint64_t fromMs, uint64_t toMs)
    {
        for (uint64_t t = fromMs; t < toMs; t += 20U) {
            last = rules.step(in, t);
            falling += (last.tone == Tone::Failure) ? 1 : 0;
            rising += (last.tone == Tone::Recovery) ? 1 : 0;
        }
    }
};

void testRules()
{
    WarningInput in = moving();
    Run run;
    run.until(in, 10000U, 11000U);
    check((run.last.emergency == Lamp::Off) && (run.last.stability == Lamp::Off) && (run.last.beeps == Beeps::None) && (run.falling == 0), "nothing to tell: silent and dark");
    in.report.emergencyWarning = 1U;
    run.until(in, 11000U, 11100U);
    check((run.last.emergency == Lamp::AboutToBrake) && (run.last.beeps == Beeps::AboutToBrake), "about to brake: slow beeps and blink");
    in.report.emergencyBraking = 1U;
    run.until(in, 11100U, 11200U);
    check((run.last.emergency == Lamp::Acting) && (run.last.beeps == Beeps::Braking), "braking: fast beeps and blink, over the warning");
    in.speedKmh = 0.0F;
    run.until(in, 11200U, 13100U);
    const bool still = run.last.beeps == Beeps::Braking;
    run.until(in, 13100U, 13400U);
    check(still && (run.last.beeps == Beeps::None) && (run.last.emergency == Lamp::Off), "standing for more than 2 s, with the brake still on: the braking warnings stop");
    in.speedKmh = 3.0F;
    run.until(in, 13400U, 13500U);
    check(run.last.beeps == Beeps::Braking, "moving again: they return at once");

    in = moving();
    in.report.emergencyUnavailable = 1U;
    Run failing;
    failing.until(in, 20000U, 20040U);
    const bool lampAtOnce = (failing.last.emergency == Lamp::Failed) && (failing.falling == 0);
    failing.until(in, 20040U, 30000U);
    check(lampAtOnce && (failing.falling == 1) && (failing.rising == 0), "emergency braking unable to act: telltale at once, one falling tone after a second, then silence");
    in.report.emergencyBraking = 1U;
    failing.until(in, 30000U, 30100U);
    check((failing.last.emergency == Lamp::Failed) && (failing.last.beeps == Beeps::Braking), "a failed telltale stays steady while the beeps announce a braking");
    in = moving();
    failing.until(in, 30100U, 30600U);
    in.report.emergencyUnavailable = 1U;
    failing.until(in, 30600U, 31000U);
    check((failing.falling == 1) && (failing.rising == 0), "able again for half a second: the same failure, no tone");
    in = moving();
    failing.until(in, 31000U, 33000U);
    check((failing.falling == 1) && (failing.rising == 1) && (failing.last.emergency == Lamp::Off), "able for a second: one rising tone");

    Run both;
    in = moving();
    in.report.emergencyUnavailable = 1U;
    in.report.stabilityUnavailable = 1U;
    both.until(in, 40000U, 42000U);
    in.report.emergencyUnavailable = 0U;
    both.until(in, 42000U, 45000U);
    const bool oneLeft = (both.falling == 1) && (both.rising == 0) && (both.last.stability == Lamp::Failed);
    in.report.stabilityUnavailable = 0U;
    both.until(in, 45000U, 47000U);
    check(oneLeft && (both.rising == 1), "two functions failing together: one falling tone, and the rising one only when the last is able again");
    in.report.stabilityActing = 1U;
    both.until(in, 47000U, 47100U);
    check((both.last.stability == Lamp::Acting) && (both.last.beeps == Beeps::None) && (both.falling == 1), "the stability control acting: its telltale blinks, no sound");

    Run lost;
    WarningInput nothing;
    lost.until(nothing, 50000U, 52000U);
    const bool quietAtStart = !lost.last.dataLost;
    in = moving();
    in.report.emergencyUnavailable = 1U;
    lost.until(in, 52000U, 54000U);
    lost.until(nothing, 54000U, 55000U);
    check(quietAtStart && lost.last.dataLost && (lost.last.emergency == Lamp::Off) && (lost.last.beeps == Beeps::None) && (lost.rising == 0),
          "vehicle data lost: told only once there were data; nothing else is claimed and no recovery is sounded");

    Run pack;
    in = moving();
    in.batteryLow = true;
    pack.until(in, 60000U, 60500U);
    const bool notAtOnce = pack.falling == 0;
    pack.until(in, 60500U, 70000U);
    pack.until(nothing, 70000U, 75000U);
    pack.until(in, 75000U, 78000U);
    check(notAtOnce && (pack.falling == 1) && (pack.rising == 0) && (pack.last.beeps == Beeps::None), "a low pack: one falling tone after a second, not again after a loss of the link");
    in.batteryLow = false;
    pack.until(in, 78000U, 80000U);
    in.batteryLow = true;
    pack.until(in, 80000U, 82000U);
    check((pack.falling == 2) && (pack.rising == 0), "a pack that was better and is low again is told again; none is told as gone");

    check(emergencyLampLit(Lamp::AboutToBrake, 2000U) && !emergencyLampLit(Lamp::AboutToBrake, 2500U) && emergencyLampLit(Lamp::Acting, 2000U) &&
              !emergencyLampLit(Lamp::Acting, 2250U) && emergencyLampLit(Lamp::Failed, 2250U) && !emergencyLampLit(Lamp::Off, 2000U) &&
              stabilityLampLit(Lamp::Acting, 3000U) && !stabilityLampLit(Lamp::Acting, 3250U) && stabilityLampLit(Lamp::Failed, 3250U),
          "blinks: 0.5 s while about to brake, 0.25 s while acting, steady when failed");
}

struct Played {
    uint64_t atMs;
    Sound sound;
};

/* The voice from `fromMs` to `toMs` in steps of 5 ms; a tone in `warnings` is given on the first step only. */
struct Talk {
    WarningVoice voice{};
    std::vector<Played> played{};
    uint64_t lowFromMs = 0U;   // when the music was last asked down
    bool low = false;
    bool alwaysDownFirst = true;
    void until(Warnings warnings, uint64_t fromMs, uint64_t toMs)
    {
        for (uint64_t t = fromMs; t < toMs; t += 5U) {
            const VoiceStep step = voice.step(warnings, t);
            warnings.tone = Tone::None;
            lowFromMs = (step.lower && !low) ? t : lowFromMs;
            low = step.lower;
            if (step.start) {
                played.push_back({t, step.sound});
                alwaysDownFirst = alwaysDownFirst && step.lower && ((t - lowFromMs) >= (kLowerFirstMs - 5U));
            }
        }
    }
};

void testVoice()
{
    Warnings w;
    Talk beeps;
    w.beeps = Beeps::AboutToBrake;
    beeps.until(w, 10300U, 16100U);
    const bool slow = (beeps.played.size() == 3U) && (beeps.played[0].atMs == 12000U) && (beeps.played[1].atMs == 14000U) && (beeps.played[2].atMs == 16000U);
    w.beeps = Beeps::Braking;
    beeps.until(w, 16100U, 19100U);
    const bool fast = (beeps.played.size() == 6U) && (beeps.played[3].atMs == 17000U) && (beeps.played[5].atMs == 19000U);
    check(slow && fast && beeps.low, "beeps fall on whole multiples of 2 s while about to brake and of 1 s while braking, the music low between them");
    w.beeps = Beeps::None;
    beeps.until(w, 19100U, 20000U);
    check(beeps.alwaysDownFirst && !beeps.low && (beeps.played.size() == 6U), "the music is down before each warning and comes back after the last");

    Talk tone;
    Warnings t;
    t.tone = Tone::Failure;
    tone.until(t, 30000U, 33000U);
    check((tone.played.size() == 1U) && (tone.played[0].sound == Sound::Failure) && (tone.played[0].atMs == (30000U + kLowerFirstMs)) && !tone.low && tone.alwaysDownFirst,
          "a tone sounds once, after the music has had time to go down");

    Talk ping;
    Warnings gone;
    gone.dataLost = true;
    ping.until(gone, 40000U, 47000U);
    const bool three = (ping.played.size() == 3U) && (ping.played[0].sound == Sound::Ping) && ((ping.played[1].atMs - ping.played[0].atMs) == kPingPeriodMs);
    check(three && ping.alwaysDownFirst, "vehicle data lost: a ping at once and every 3 s, the music lowered for each");
    gone.dataLost = false;
    ping.until(gone, 47000U, 52000U);
    check((ping.played.size() == 3U) && !ping.low, "data back: no more pings");
    Warnings idle;
    ping.until(idle, 52000U, 53000U);
    check(!ping.low, "nothing to tell: the music is left alone");
}

void testSounds(const char* directory)
{
    static constexpr std::array<const char*, kSounds> names{{"beep", "failure", "recovery", "ping"}};
    bool lengths = true;
    bool bounded = true;
    for (std::size_t i = 0U; i < kSounds; ++i) {
        const Sound sound = static_cast<Sound>(i);
        const std::vector<std::int16_t> samples = makeSound(sound);
        const uint64_t ms = (samples.size() * 1000U) / (static_cast<std::size_t>(kSoundRate) * kSoundChannels);
        lengths = lengths && ((ms + 2U) >= soundMs(sound)) && (ms <= soundMs(sound));
        const auto loudest = std::max_element(samples.begin(), samples.end());
        bounded = bounded && (*loudest > 8000) && (*loudest < 20000) && (samples.front() == 0) && (std::abs(static_cast<int>(samples.back())) < 100);
        if (directory != nullptr) {
            std::ofstream out(std::string(directory) + "/" + names[i] + ".raw", std::ios::binary);
            out.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(samples.size() * sizeof(std::int16_t)));
        }
    }
    check(lengths, "each sound lasts as long as it says");
    check(bounded, "each sound is audible, below two thirds of full scale, and starts and ends quietly");
}

void testDuck()
{
    DuckWatch watch;
    SinkSeen sink{false, true, 1U, 77U};
    uint32_t ended = 0U;
    for (uint64_t t = 1000U; t < 1200U; t += 5U) {
        ++sink.beat;
        ended |= watch.step(true, sink, t);
    }
    sink.lowered = true;
    for (uint64_t t = 1200U; t < 3000U; t += 5U) {
        ++sink.beat;
        ended |= watch.step(true, sink, t);
    }
    check(ended == 0U, "music lowered in time and its program alive: left alone");
    uint64_t endedAt = 0U;
    for (uint64_t t = 3000U; t < 5000U; t += 5U) {   // it stops showing that it is alive
        const uint32_t pid = watch.step(true, sink, t);
        endedAt = (pid == 77U) ? t : endedAt;
        ended += (pid != 0U) ? 1U : 0U;
    }
    check((ended == 1U) && (endedAt > 3400U) && (endedAt <= 3510U), "its program silent for half a second while playing and asked: ended, once");
    DuckWatch refused;
    SinkSeen loud{false, true, 1U, 78U};
    uint64_t at = 0U;
    for (uint64_t t = 1000U; (t < 2000U) && (at == 0U); t += 5U) {
        ++loud.beat;
        at = (refused.step(true, loud, t) == 78U) ? t : 0U;
    }
    check((at > 1200U) && (at <= 1210U), "its program alive but not lowering: ended after 0.2 s");
    DuckWatch spared;
    SinkSeen paused{false, false, 5U, 79U};
    SinkSeen absent{};
    uint32_t any = 0U;
    for (uint64_t t = 1000U; t < 3000U; t += 5U) {
        any |= spared.step(true, paused, t);
        any |= spared.step(false, loud, t);
        any |= spared.step(true, absent, t);
    }
    check(any == 0U, "not playing, not asked or not there: nothing is ended");
}

}  // namespace

int main(int argc, char** argv)
{
    testRules();
    testVoice();
    testSounds((argc > 1) ? argv[1] : nullptr);
    testDuck();
    std::cout << ((failures == 0) ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return (failures == 0) ? 0 : 1;
}
