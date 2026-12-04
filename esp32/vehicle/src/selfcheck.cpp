#include "selfcheck.hpp"

#include <Arduino.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "sensors.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint8_t kSpareChannel = 12;
constexpr int kMotionReads = 500;
constexpr int kRangeReads = 30;

const char* verdict(bool ok) { return ok ? "ok  " : "FAIL"; }

void checkPwm(Pca9685& pca)
{
    const bool ok = pca.verify(kSpareChannel, 1234) && pca.verify(kSpareChannel, kPcaFull) && pca.verify(kSpareChannel, 0);
    Serial.printf("%s PWM driver: values and 50 Hz read back on the spare channel\n", verdict(ok));
}

void checkMotion(TwoWire& bus)
{
    int failed = 0;
    int repeated = 0;
    float least = 1000.0F;
    float most = 0.0F;
    Motion motion;
    std::array<float, 3> before{};
    std::array<float, 3> sum{};
    for (int i = 0; i < kMotionReads; ++i) {
        if (!readMotion(bus, motion)) {
            ++failed;
            continue;
        }
        const float total = std::sqrt((motion.accelG[0] * motion.accelG[0]) + (motion.accelG[1] * motion.accelG[1]) + (motion.accelG[2] * motion.accelG[2]));
        least = std::min(least, total);
        most = std::max(most, total);
        repeated += ((motion.accelG == before) && (i > 0)) ? 1 : 0;
        before = motion.accelG;
        for (size_t axis = 0; axis < 3; ++axis) {
            sum[axis] += motion.accelG[axis];
        }
        delay(4);
    }
    const int good = kMotionReads - failed;
    const bool ok = (failed == 0) && (repeated < (kMotionReads / 10)) && (least > 0.9F) && (most < 1.1F);
    Serial.printf("%s motion sensor 0x%02X: %d reads, %d failed, %d like the one before, total %.3f to %.3f g (lying still: about 1)\n", verdict(ok), motion.identity, kMotionReads, failed,
                  repeated, least, most);
    if (good > 0) {
        const float x = sum[0] / static_cast<float>(good);
        const float y = sum[1] / static_cast<float>(good);
        const float z = sum[2] / static_cast<float>(good);
        Serial.printf("     mean %+.3f %+.3f %+.3f g: %.0f degrees from lying flat\n", x, y, z, std::acos(z / std::sqrt((x * x) + (y * y) + (z * z))) * 57.2958F);
    }
}

void checkBattery(TwoWire& bus)
{
    float volts = 0.0F;
    const bool ok = batteryMonitorAsAfterReset(bus) && readBatteryVolts(bus, volts);
    Serial.printf("%s battery monitor: configuration as after a reset, %.2f V on its input\n", verdict(ok), volts);
}

void checkRanges()
{
    std::array<std::array<uint32_t, kRangeReads>, kCorners> got{};
    std::array<int, kCorners> count{};
    for (int i = 0; i < kRangeReads; ++i) {
        for (uint8_t corner = 0; corner < kCorners; ++corner) {
            const uint32_t mm = readRangeMm(corner);
            if (mm != 0) {
                got[corner][count[corner]++] = mm;
            }
            delay(30);   // so that one corner does not hear another's echo
        }
    }
    for (uint8_t corner = 0; corner < kCorners; ++corner) {
        if (count[corner] == 0) {
            Serial.printf("--   %s: no echo in %d tries (not connected?)\n", kCornerNames[corner], kRangeReads);
            continue;
        }
        std::sort(got[corner].begin(), got[corner].begin() + count[corner]);
        Serial.printf("%s %s: %d of %d echoes, %u to %u mm, middle %u mm\n", verdict(count[corner] == kRangeReads), kCornerNames[corner], count[corner], kRangeReads,
                      static_cast<unsigned>(got[corner][0]), static_cast<unsigned>(got[corner][count[corner] - 1]), static_cast<unsigned>(got[corner][count[corner] / 2]));
    }
}

}  // namespace

void selfCheck(TwoWire& bus0, Pca9685& pca)
{
    checkPwm(pca);
    checkMotion(bus0);
    checkBattery(bus0);
    checkRanges();
}

}  // namespace sdv::vehicle
