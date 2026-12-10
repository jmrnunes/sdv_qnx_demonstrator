/* The truck's brake (esp32/vehicle/src/brake_control.hpp): each rule of its header, ticked as the vehicle does. */
#include "brake_control.hpp"

#include <cmath>
#include <cstdio>

namespace {

using sdv::vehicle::BrakeControl;
using sdv::vehicle::BrakeDrive;
using sdv::vehicle::BrakeInput;
using sdv::vehicle::BrakeOutput;
using sdv::vehicle::SpeedDirection;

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

BrakeInput input(uint8_t brake, char gear, float speed, int8_t direction, uint32_t nowMs, float accel = 0.0F)
{
    BrakeInput in;
    in.brakePct = brake;
    in.gear = gear;
    in.speedMps = speed;
    in.direction = direction;
    in.nowMs = nowMs;
    in.accelXMps2 = accel;
    return in;
}

/* `ticks` ticks from `startMs` with the same input but the time; the last answer. */
BrakeOutput run(BrakeControl& brake, BrakeInput in, uint32_t startMs, int ticks)
{
    BrakeOutput out;
    for (int n = 0; n < ticks; ++n) {
        in.nowMs = startMs + (static_cast<uint32_t>(n) * BrakeControl::kTickMs);
        out = brake.step(in);
    }
    return out;
}

}  // namespace

int main()
{
    {
        BrakeControl brake;
        const BrakeOutput out = run(brake, input(100, 'D', 0.0F, 0, 0), 0, 10);
        check(out.drive == BrakeDrive::Coast, "braking from a stop never pushes");
    }
    {
        BrakeControl brake;
        BrakeOutput out = brake.step(input(100, 'D', 1.0F, 1, 0));
        check((out.drive == BrakeDrive::Thrust) && near(out.dutyPct, 20.0F), "full brake while moving: the push rises 20 % a tick (1000 %/s)");
        out = brake.step(input(100, 'D', 1.0F, 1, 20));
        check(near(out.dutyPct, 40.0F), "second tick 40 %");
        out = run(brake, input(100, 'D', 1.0F, 1, 0), 40, 5);
        check(near(out.dutyPct, 50.0F), "and no more than the cap of 50 %");
        out = brake.step(input(100, 'D', 0.0F, 0, 200));
        check((out.drive == BrakeDrive::Thrust) && near(out.dutyPct, 30.0F), "stopped: the push falls at the same rate, not at once");
        out = run(brake, input(100, 'D', 0.0F, 0, 0), 220, 3);
        check(out.drive == BrakeDrive::Coast, "and is off once it reaches 0");
    }
    {
        BrakeControl brake;
        const BrakeOutput out = run(brake, input(40, 'D', 1.0F, 1, 0), 0, 10);
        check(near(out.dutyPct, 20.0F), "the push is in proportion: 40 % brake gives 20 %");
    }
    {
        BrakeControl brake;
        check(run(brake, input(100, 'N', 1.0F, 1, 0), 0, 5).drive == BrakeDrive::Coast, "in N the motor coasts");
        check(run(brake, input(100, 'P', 1.0F, 1, 0), 0, 5).drive == BrakeDrive::Coast, "in P the motor coasts");
        check(run(brake, input(100, 'R', -1.0F, -1, 0), 0, 5).drive == BrakeDrive::Thrust, "in R it pushes (the caller turns it forward)");
    }
    {
        BrakeControl brake;
        BrakeOutput out = run(brake, input(100, 'D', 1.0F, 1, 0), 0, 101);   // 2000 ms of "still moving"
        check(out.dutyPct > 0.0F, "still pushing at 2000 ms");
        out = run(brake, input(100, 'D', 1.0F, 1, 0), 2020, 4);
        check(brake.timedOut() && (out.drive == BrakeDrive::Coast), "after 2000 ms without a stop the reading is not trusted: the push ramps off");
        out = run(brake, input(100, 'D', 1.0F, 1, 0), 2100, 10);
        check(out.drive == BrakeDrive::Coast, "and stays off for the rest of this brake");
        brake.step(input(0, 'D', 1.0F, 1, 2400));
        out = run(brake, input(100, 'D', 1.0F, 1, 0), 2420, 3);
        check(!brake.timedOut() && (out.drive == BrakeDrive::Thrust), "a new brake starts afresh");
    }
    {
        BrakeControl brake;
        brake.step(input(100, 'D', 1.0F, 1, 0));
        brake.step(input(2, 'D', 1.0F, 1, 20));
        check(near(brake.dutyPct(), 1.0F), "a brake at 2 % counts as released: the state is forgotten, the push starts again from 0 (1 %, in proportion)");
    }
    {
        BrakeControl brake;
        run(brake, input(100, 'D', 0.1F, 0, 0), 0, 3);     // a crawl: no direction yet
        run(brake, input(100, 'D', 0.5F, 1, 0), 60, 3);    // then forward
        BrakeOutput out = brake.step(input(100, 'D', -0.5F, -1, 120));
        check(near(brake.authorityPct(), 60.0F), "the start direction is taken at the first tick that has one; turning against it cuts the cap 40 % a tick");
        out = run(brake, input(100, 'D', -0.5F, -1, 0), 140, 2);
        check(near(brake.authorityPct(), 0.0F) && (out.dutyPct < 50.0F), "down to 0 in two more ticks, and the push follows");
        out = run(brake, input(100, 'D', -0.5F, -1, 0), 180, 3);
        check(out.drive == BrakeDrive::Coast, "without the accelerometer's confirmation no pulse: the motor coasts");
        check(!brake.pulseFired(), "no pulse fired");
        run(brake, input(100, 'D', 0.5F, 1, 0), 240, 1);
        check(near(brake.authorityPct(), 3.0F), "direction agrees again: the cap comes back slowly (3 % a tick)");
    }
    {
        BrakeControl brake;
        run(brake, input(100, 'D', 0.5F, 1, 0, -3.0F), 0, 5);
        run(brake, input(100, 'D', -0.5F, -1, 0, -3.0F), 100, 3);
        BrakeOutput out = brake.step(input(100, 'D', -0.5F, -1, 160, -3.0F));
        check(brake.pulseFired() && (out.drive == BrakeDrive::Short) && near(out.dutyPct, 20.0F), "cap at 0, still against, force confirmed: one short-brake pulse of 20 %");
        out = run(brake, input(100, 'D', -0.5F, -1, 0, -3.0F), 180, 4);
        check(out.drive == BrakeDrive::Short, "it lasts 100 ms");
        out = run(brake, input(100, 'D', -0.5F, -1, 0, -3.0F), 280, 10);
        check(out.drive == BrakeDrive::Coast, "then ends, and does not fire again in this brake");
    }
    {
        SpeedDirection filter;
        check((filter.filter(0.1F) > 0.0F) && (filter.direction() == 1), "below 1 km/h any sign is believed");
        filter.filter(0.5F);
        check((filter.filter(-0.6F) > 0.0F) && (filter.direction() == 1), "above it a sudden turn round is a reading error: the believed sign stays");
        filter.filter(-0.1F);
        check((filter.direction() == -1) && (filter.filter(-0.6F) < 0.0F), "after passing near 0 the new direction is believed");
    }
    std::printf("%s\n", (failures == 0) ? "all checks passed" : "CHECKS FAILED");
    return (failures == 0) ? 0 : 1;
}
