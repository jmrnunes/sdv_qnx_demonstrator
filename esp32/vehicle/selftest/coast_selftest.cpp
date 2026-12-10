/* The throttle's inertia (esp32/vehicle/src/traction.hpp, coastDown): up at once, down at most kCoastDownPctPerS. */
#include "traction.hpp"

#include <cmath>
#include <cstdio>

namespace {

int failures = 0;

void check(bool good, const char* what)
{
    std::printf("%s  %s\n", good ? "PASS" : "FAIL", what);
    failures += good ? 0 : 1;
}

bool near(float a, float b)
{
    return std::fabs(a - b) < 0.01F;
}

}  // namespace

int main()
{
    using sdv::vehicle::coastDown;
    check(near(coastDown(10.0F, 40.0F, 0.02F), 40.0F), "more throttle: the duty rises at once");
    check(near(coastDown(50.0F, 0.0F, 0.1F), 46.5F), "let off: 3.5 % in 0.1 s (35 %/s)");
    check(near(coastDown(50.0F, 0.0F, 2.0F), 0.0F), "and never below the target");
    check(near(coastDown(50.0F, 30.0F, 1.0F), 30.0F), "a smaller throttle: down to its duty, not to 0");
    check(near(coastDown(50.0F, 0.0F, 0.0F), 50.0F), "no time: no fall");
    float duty = 50.0F;
    int ticks = 0;
    while (duty > 0.0F) {
        duty = coastDown(duty, 0.0F, 0.02F);
        ++ticks;
    }
    check((ticks >= 71) && (ticks <= 72), "from 50 % to 0 in about 1.4 s of 20 ms ticks");
    std::printf("%s\n", (failures == 0) ? "all checks passed" : "CHECKS FAILED");
    return (failures == 0) ? 0 : 1;
}
