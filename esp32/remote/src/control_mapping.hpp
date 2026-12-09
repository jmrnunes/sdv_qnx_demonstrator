/* What the remote's four analog controls mean (C++17, no Arduino calls, so the laptop test uses it): the potentiometers on the ADS1115, as raw counts of its
 * +/-4.096 V range (one count is 0.125 mV), into the driver's demands.
 *
 * The calibration below was measured on 2026-12-06 with the remote on the table, each control moved to its ends once or twice, and read as the board printed
 * it. It is one session: the dead bands, the margin and the length of the average are chosen, not measured. Lower raw is the right for the steering and the
 * throttle for the pedal, which is how the controls are wired today; a control wired the other way round is turned over here. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace sdv::remote {

constexpr int kSteeringCentre = 13184;      // 1.648 V
constexpr int kSteeringRightEnd = 6576;     // 0.822 V, full right
constexpr int kSteeringLeftEnd = 18528;     // 2.316 V, full left
constexpr int kPedalRest = 12864;           // 1.608 V
constexpr int kThrottleEnd = 10000;         // 1.250 V, throttle at the most
constexpr int kBrakeEnd = 15952;            // 1.994 V, brake at the most
constexpr std::array<int, 4> kGearLevels = {13408, 16336, 19440, 22496};   // P, R, N, D: 1.676, 2.042, 2.430, 2.812 V

/* The trim, measured on 2026-12-06 (run of the whole range): the potentiometer is across the supply, so it reads from 0 (one end) to the rail (the other); its
 * rest was 13952 to 14240 in that run (15120 to 15470 in the sessions before it: the rest moves by about 1 % of the travel between sessions). Left is the low
 * reading, right the high one, from the order of the moves only. Every reading is the trim's: a wire off cannot be told from it (the core limits the trim to 10 % of
 * the steering range, so the harm is limited). */
constexpr int kTrimCentre = 14100;          // 1.763 V
constexpr int kTrimLeftEnd = 0;             // full left
constexpr int kTrimRightEnd = 26336;        // 3.292 V, full right
constexpr int kTrimDeadPct = 3;

constexpr int kSteeringWireOff = 5000;      // 0.625 V: below this the steering is not read (a wire off reads about 0.6 V); the wheel has no stop, so any reading past an end is full lock
constexpr int kSteeringDeadPct = 3;         // around the centre the steering reads zero
constexpr int kPedalDeadPct = 5;            // around the rest the pedal asks for nothing
constexpr int kSpanMargin = 1200;           // 0.15 V: a reading farther beyond an end than this is not a reading of that control (a wire off reads about 0.6 V)
constexpr size_t kAverageSamples = 8;       // each control is the average of its last readings
constexpr uint32_t kGearHoldMs = 150;       // a new gear counts once the lever has stayed in its zone this long

/* The average of the last `kAverageSamples` readings of one control. Not valid until it has that many. */
class Average {
public:
    void add(int raw);
    bool full() const { return count_ >= kAverageSamples; }
    int value() const;
    void clear() { count_ = 0; next_ = 0; }

private:
    std::array<int, kAverageSamples> samples_{};
    size_t count_ = 0;
    size_t next_ = 0;
};

/* Steering, -100 full left to +100 full right; a reading past either end stays at the full value. `ok` is false for a reading below `kSteeringWireOff`; the result is then 0. */
int steeringPct(int raw, bool& ok);

/* The steering trim, -100 full left to +100 full right of its travel (how much of the steering it is worth is the safety core's to decide). Every reading is a
 * trim; `ok` is always true and is there only to match the other controls. */
int trimPct(int raw, bool& ok);

/* Throttle and brake, 0 to 100 each (one or neither is not zero). `ok` as above; both are then 0. */
void pedalPct(int raw, int& throttle, int& brake, bool& ok);

/* The gear the lever is in, 'P' 'R' 'N' 'D', by the nearest of the levels (the borders lie half way between them). `ok` is false for a reading beyond the lever's
 * span; the result is then 'P', and the caller keeps the gear it had. */
char gearOf(int raw, bool& ok);

/* The gear the remote asks for. The lever's zones leave no gap between them; the gear changes only when the averaged reading has stayed in another zone for
 * `kGearHoldMs`, and a reading beyond the lever's span changes nothing, so a short fault of the reading does not move the lever's gear. */
class GearSelector {
public:
    char gear() const { return gear_; }
    /* `fresh`: the average is complete and recent. */
    void update(int raw, bool fresh, uint32_t nowMs);

private:
    char gear_ = 'P';
    char candidate_ = 'P';
    uint32_t sinceMs_ = 0;
};

}  // namespace sdv::remote
