/* The truck's brake (esp32/vehicle/src/brake_control.hpp): each rule of its header, ticked as the vehicle does. */
#include "brake_control.hpp"

#include <cmath>
#include <cstdio>

namespace {

using sdv::vehicle::BrakeControl;
using sdv::vehicle::BrakeInput;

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

BrakeInput input(uint8_t brake, char gear, float speed)
{
    BrakeInput in;
    in.brakePct = brake;
    in.gear = gear;
    in.speedMps = speed;
    return in;
}

float run(BrakeControl& brake, const BrakeInput& in, int ticks)
{
    float duty = 0.0F;
    for (int n = 0; n < ticks; ++n) {
        duty = brake.step(in);
    }
    return duty;
}

}  // namespace

int main()
{
    {
        BrakeControl brake;
        check(near(run(brake, input(100, 'D', 0.0F), 10), 0.0F), "braking from a stop never pushes");
    }
    {
        BrakeControl brake;
        check(near(brake.step(input(100, 'D', 1.0F)), 20.0F), "full brake while moving: the push rises 20 % a tick (1000 %/s)");
        check(near(brake.step(input(100, 'D', 1.0F)), 40.0F), "second tick 40 %");
        check(near(run(brake, input(100, 'D', 1.0F), 5), 50.0F), "and no more than 50 %");
        check(near(brake.step(input(100, 'D', 0.0F)), 30.0F), "stopped: the push falls at the same rate");
        check(near(run(brake, input(100, 'D', 0.0F), 3), 0.0F), "and is off once it reaches 0");
    }
    {
        BrakeControl brake;
        check(near(run(brake, input(40, 'D', 1.0F), 10), 20.0F), "the push is in proportion: 40 % brake gives 20 %");
        check(near(run(brake, input(40, 'D', -1.0F), 1), 20.0F), "only the size of the speed counts");
    }
    {
        BrakeControl brake;
        check(near(run(brake, input(100, 'N', 1.0F), 5), 0.0F), "in N the motor coasts");
        check(near(run(brake, input(100, 'P', 1.0F), 5), 0.0F), "in P the motor coasts");
        check(near(run(brake, input(100, 'R', -1.0F), 5), 50.0F), "in R it pushes (the caller turns it forward)");
        brake.reset();
        check(near(brake.dutyPct(), 0.0F), "reset forgets the push");
    }
    std::printf("%s\n", (failures == 0) ? "all checks passed" : "CHECKS FAILED");
    return (failures == 0) ? 0 : 1;
}
