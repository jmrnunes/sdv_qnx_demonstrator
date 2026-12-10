/* The speed sensor's arithmetic (esp32/vehicle/src/speed_sensor.hpp): the step across the end of a turn, and the wheel speed from counts. */
#include "speed_sensor.hpp"

#include <cmath>
#include <cstdio>

namespace {

int failures = 0;

void check(bool good, const char* what)
{
    std::printf("%s  %s\n", good ? "PASS" : "FAIL", what);
    failures += good ? 0 : 1;
}

}  // namespace

int main()
{
    using namespace sdv::vehicle;
    check((unwrapStep(100, 300) == 200) && (unwrapStep(300, 100) == -200), "a plain step forward and backward");
    check(unwrapStep(4090, 10) == 16, "forward across the end of the turn is a small positive step");
    check(unwrapStep(10, 4090) == -16, "backward across the end of the turn is a small negative step");
    check((unwrapStep(0, 2048) == 2048) && (unwrapStep(0, 2049) == -2047), "half a turn is the limit: beyond it the step is read the other way");
    const float oneTurnPerS = wheelSpeedMps(4096, 1.0F);
    check(std::fabs(oneTurnPerS - (0.385F * 0.34F)) < 1e-6F, "one sensor turn a second is 0.385 wheel turns of 0.34 m");
    check(std::fabs(wheelSpeedMps(-2048 * 45, 2.0F) + 22.5F * 0.385F * 0.34F / 2.0F * 1.0F) < 1e-4F, "negative counts give a backward speed");
    check(wheelSpeedMps(1000, 0.0F) == 0.0F, "no time: no speed, not a division by zero");
    int8_t direction = 0;
    const float oneMps = 1.0F / (0.385F * 0.34F) * 4096.0F;   // counts a second at 1 m/s
    check(std::fabs(sampleSpeed(static_cast<int>(oneMps / 1250.0F + 0.5F), 800, direction) - 36.0F) < 0.6F, "a sample at 1 m/s over 800 us is 36 (the truck's km/h times 10)");
    direction = 0;
    check((sampleSpeed(1, 800, direction) > 0.0F) && (direction == 1), "below 1 km/h any sign is believed");
    sampleSpeed(20, 800, direction);
    check((sampleSpeed(-20, 800, direction) > 0.0F) && (direction == 1), "above it a sudden turn round is a reading error: the believed sign stays");
    sampleSpeed(-1, 800, direction);
    check((direction == -1) && (sampleSpeed(-20, 800, direction) < 0.0F), "after passing near 0 the new direction is believed");
    check(std::fabs(sampleSpeed(2000, 800, direction)) == 200.0F, "clamped to 200");
    check(sampleSpeed(5, 0, direction) == 0.0F, "no time: 0, not a division by zero");
    const float oneSensorTurnPerS = 0.385F * 0.34F;   // wheel m/s
    check(motorRpm(oneSensorTurnPerS) == 228, "one sensor turn a second is 60 sensor rpm, 228 at the motor (3.8 to 1)");
    check(motorRpm(-oneSensorTurnPerS) == 228, "backward: the same size");
    check(motorRpm(0.0F) == 0, "standing: 0");
    check(motorRpm(1000.0F) == 65535, "clamped to 65535");
    std::printf("%s\n", (failures == 0) ? "all checks passed" : "CHECKS FAILED");
    return (failures == 0) ? 0 : 1;
}
