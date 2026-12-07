/* See driver_controls.hpp. */
#include "driver_controls.hpp"

#include <Arduino.h>

namespace sdv::remote {

namespace {

constexpr int kSdaPin = 22;   // as wired on 2026-12-06 (the first plan had SDA on 21)
constexpr int kSclPin = 21;

}  // namespace

bool DriverControls::begin()
{
    return adc_.begin(kSdaPin, kSclPin);
}

bool DriverControls::fresh(uint8_t channel, uint32_t nowMs) const
{
    return average_[channel].full() && ((nowMs - readAtMs_[channel]) < kStaleMs);
}

void DriverControls::step(uint32_t nowMs, Demands& demands)
{
    uint8_t channel = 0;
    int16_t raw = 0;
    if (adc_.step(channel, raw)) {
        average_[channel].add(raw);
        readAtMs_[channel] = nowMs;
    }
    bool ok = false;
    // A control that is not read, or reads beyond what it can give, asks for nothing: no steering, no pedal; the gear stays as it was.
    demands.steeringPct = static_cast<int8_t>(fresh(0, nowMs) ? steeringPct(average_[0].value(), ok) : 0);
    int throttle = 0;
    int brake = 0;
    if (fresh(1, nowMs)) {
        pedalPct(average_[1].value(), throttle, brake, ok);
    }
    demands.throttlePct = static_cast<uint8_t>(throttle);
    demands.brakePct = static_cast<uint8_t>(brake);
    demands.trimPct = static_cast<int8_t>(fresh(3, nowMs) ? trimPct(average_[3].value(), ok) : 0);   // not read, or not the trim's reading: no trim
    gear_.update(average_[2].value(), fresh(2, nowMs), nowMs);
    demands.gear = gear_.gear();
}

void DriverControls::print(uint32_t nowMs) const
{
    bool steerOk = false;
    bool pedalOk = false;
    bool gearOk = false;
    int throttle = 0;
    int brake = 0;
    const int steer = steeringPct(average_[0].value(), steerOk);
    pedalPct(average_[1].value(), throttle, brake, pedalOk);
    const char zone = gearOf(average_[2].value(), gearOk);
    Serial.printf("controls (average of %u readings; failed transfers %lu)\n", static_cast<unsigned>(kAverageSamples), static_cast<unsigned long>(adc_.transferFailures()));
    Serial.printf("  A0 steering  %5d  %+4d %%      %s%s\n", average_[0].value(), steer, steerOk ? "ok" : "OUT OF RANGE", fresh(0, nowMs) ? "" : "  not read");
    Serial.printf("  A1 throttle/brake %5d  throttle %3d %%  brake %3d %%  %s%s\n", average_[1].value(), throttle, brake, pedalOk ? "ok" : "OUT OF RANGE", fresh(1, nowMs) ? "" : "  not read");
    Serial.printf("  A2 gear lever %5d  zone %c  asked %c  %s%s\n", average_[2].value(), zone, gear_.gear(), gearOk ? "ok" : "OUT OF RANGE", fresh(2, nowMs) ? "" : "  not read");
    bool trimOk = false;
    const int trim = trimPct(average_[3].value(), trimOk);
    Serial.printf("  A3 trim      %5d  %+4d %%      %s%s\n", average_[3].value(), trim, trimOk ? "ok" : "OUT OF RANGE", fresh(3, nowMs) ? "" : "  not read");
}

}  // namespace sdv::remote
