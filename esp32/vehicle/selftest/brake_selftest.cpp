/* The truck's brake (esp32/vehicle/src/brake_control.hpp): each rule of its header, ticked as the vehicle does. */
#include "brake_control.hpp"

#include <cmath>
#include <cstdio>

namespace {

using sdv::vehicle::BrakeControl;
using sdv::vehicle::BrakeDrive;
using sdv::vehicle::BrakeInput;
using sdv::vehicle::BrakeOutput;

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
    in.speed = (speed < 0.0F) ? -speed : speed;
    in.direction = direction;
    in.nowMs = nowMs;
    in.accelXG = accel;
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
        BrakeOutput out = brake.step(input(100, 'D', 36.0F, 1, 0));
        check((out.drive == BrakeDrive::Thrust) && near(out.dutyPct, 20.0F), "full brake while moving: the push rises 20 % a tick (1000 %/s)");
        out = brake.step(input(100, 'D', 36.0F, 1, 20));
        check(near(out.dutyPct, 40.0F), "second tick 40 %");
        out = run(brake, input(100, 'D', 36.0F, 1, 0), 40, 5);
        check(near(out.dutyPct, 50.0F), "and no more than the cap of 50 %");
        out = brake.step(input(100, 'D', 0.0F, 0, 200));
        check((out.drive == BrakeDrive::Thrust) && near(out.dutyPct, 30.0F), "stopped: the push falls at the same rate, not at once");
        out = run(brake, input(100, 'D', 0.0F, 0, 0), 220, 3);
        check(out.drive == BrakeDrive::Coast, "and is off once it reaches 0");
    }
    {
        BrakeControl brake;
        const BrakeOutput out = run(brake, input(40, 'D', 36.0F, 1, 0), 0, 10);
        check(near(out.dutyPct, 20.0F), "the push is in proportion: 40 % brake gives 20 %");
    }
    {
        BrakeControl brake;
        check(run(brake, input(100, 'N', 36.0F, 1, 0), 0, 5).drive == BrakeDrive::Coast, "in N the motor coasts");
        check(run(brake, input(100, 'P', 36.0F, 1, 0), 0, 5).drive == BrakeDrive::Coast, "in P the motor coasts");
        const BrakeOutput reverse = run(brake, input(100, 'R', -36.0F, -1, 0), 0, 5);
        check((reverse.drive == BrakeDrive::Thrust) && reverse.forward, "in R, turning backward, it pushes forward");
    }
    {
        // against the turning as measured, not against the gear (2026-12-11: on the stand, wheels turning backward in D were pushed faster backward)
        BrakeControl forwardInD;
        const BrakeOutput ahead = run(forwardInD, input(100, 'D', 36.0F, 1, 0), 0, 5);
        check((ahead.drive == BrakeDrive::Thrust) && !ahead.forward, "in D, turning forward, it pushes backward");
        BrakeControl backwardInD;   // a brake that begins with the wheels already turning backward in D: after a restart, or a push that overshot
        bool everBackward = false;
        bool pushedForward = false;
        for (int n = 0; n < 60; ++n) {
            const BrakeOutput out = backwardInD.step(input(100, 'D', -36.0F, -1, static_cast<uint32_t>(n) * BrakeControl::kTickMs));
            everBackward = everBackward || ((out.drive == BrakeDrive::Thrust) && !out.forward);
            pushedForward = pushedForward || ((out.drive == BrakeDrive::Thrust) && out.forward);
        }
        check(pushedForward && !everBackward, "in D with the wheels already turning backward it pushes forward, never backward");
        BrakeControl backwardInR;
        bool everForward = false;
        for (int n = 0; n < 60; ++n) {
            const BrakeOutput out = backwardInR.step(input(100, 'R', 36.0F, 1, static_cast<uint32_t>(n) * BrakeControl::kTickMs));
            everForward = everForward || ((out.drive == BrakeDrive::Thrust) && out.forward);
        }
        check(!everForward, "in R with the wheels turning forward it pushes backward, never forward");
        BrakeControl unknown;
        check(run(unknown, input(100, 'D', 36.0F, 0, 0), 0, 10).drive == BrakeDrive::Coast, "moving with the direction not known: no push");
        BrakeControl turning;   // the push follows the turning: forward, then the wheels reverse, it pushes the other way (with the cap cut, as below)
        run(turning, input(100, 'D', 36.0F, 1, 0), 0, 5);
        const BrakeOutput after = run(turning, input(100, 'D', -36.0F, -1, 0), 100, 2);
        check((after.drive != BrakeDrive::Thrust) || after.forward, "when the wheels turn round during a brake it never pushes with them");
    }
    {
        BrakeControl brake;
        BrakeOutput out = run(brake, input(100, 'D', 36.0F, 1, 0), 0, 101);   // 2000 ms of "still moving"
        check(out.dutyPct > 0.0F, "still pushing at 2000 ms");
        out = run(brake, input(100, 'D', 36.0F, 1, 0), 2020, 4);
        check(brake.timedOut() && (out.drive == BrakeDrive::Coast), "after 2000 ms without a stop the reading is not trusted: the push ramps off");
        out = run(brake, input(100, 'D', 36.0F, 1, 0), 2100, 10);
        check(out.drive == BrakeDrive::Coast, "and stays off for the rest of this brake");
        brake.step(input(0, 'D', 36.0F, 1, 2400));
        out = run(brake, input(100, 'D', 36.0F, 1, 0), 2420, 3);
        check(!brake.timedOut() && (out.drive == BrakeDrive::Thrust), "a new brake starts afresh");
    }
    {
        BrakeControl brake;
        brake.step(input(100, 'D', 36.0F, 1, 0));
        brake.step(input(2, 'D', 36.0F, 1, 20));
        check(near(brake.dutyPct(), 1.0F), "a brake at 2 % counts as released: the state is forgotten, the push starts again from 0 (1 %, in proportion)");
    }
    {
        BrakeControl brake;
        run(brake, input(100, 'D', 3.0F, 0, 0), 0, 3);     // a crawl: no direction yet
        run(brake, input(100, 'D', 18.0F, 1, 0), 60, 3);    // then forward
        BrakeOutput out = brake.step(input(100, 'D', -18.0F, -1, 120));
        check(near(brake.authorityPct(), 60.0F), "the start direction is taken at the first tick that has one; turning against it cuts the cap 40 % a tick");
        out = run(brake, input(100, 'D', -18.0F, -1, 0), 140, 2);
        check(near(brake.authorityPct(), 0.0F) && (out.dutyPct < 50.0F), "down to 0 in two more ticks, and the push follows");
        out = run(brake, input(100, 'D', -18.0F, -1, 0), 180, 3);
        check(out.drive == BrakeDrive::Coast, "without the accelerometer's confirmation no pulse: the motor coasts");
        check(!brake.pulseFired(), "no pulse fired");
        run(brake, input(100, 'D', 18.0F, 1, 0), 240, 1);
        check(near(brake.authorityPct(), 3.0F), "direction agrees again: the cap comes back slowly (3 % a tick)");
    }
    {
        BrakeControl brake;
        run(brake, input(100, 'D', 18.0F, 1, 0, -0.3F), 0, 5);
        run(brake, input(100, 'D', -18.0F, -1, 0, -0.3F), 100, 3);
        BrakeOutput out = brake.step(input(100, 'D', -18.0F, -1, 160, -0.3F));
        check(brake.pulseFired() && (out.drive == BrakeDrive::Short) && near(out.dutyPct, 20.0F), "cap at 0, still against, force confirmed: one short-brake pulse of 20 %");
        out = run(brake, input(100, 'D', -18.0F, -1, 0, -0.3F), 180, 4);
        check(out.drive == BrakeDrive::Short, "it lasts 100 ms");
        out = run(brake, input(100, 'D', -18.0F, -1, 0, -0.3F), 280, 10);
        check(out.drive == BrakeDrive::Coast, "then ends, and does not fire again in this brake");
    }
    std::printf("%s\n", (failures == 0) ? "all checks passed" : "CHECKS FAILED");
    return (failures == 0) ? 0 : 1;
}
