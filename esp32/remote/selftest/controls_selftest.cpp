/* Native test of what the remote's potentiometer readings mean (run on the laptop; C++17): src/control_mapping.hpp. The calibration values are those read
 * from the board on 2026-12-06; the tests state what they must give. */
#include <iostream>

#include "control_mapping.hpp"
#include "joystick.hpp"
#include "link_watch.hpp"
#include "status_led_color.hpp"

namespace {

using namespace sdv::remote;

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    failures += ok ? 0 : 1;
}

void testSteering()
{
    bool ok = false;
    check((steeringPct(kSteeringCentre, ok) == 0) && ok, "steering: the centre reads zero");
    check((steeringPct(kSteeringRightEnd, ok) == 100) && ok, "steering: full right reads +100");
    check((steeringPct(kSteeringLeftEnd, ok) == -100) && ok, "steering: full left reads -100");
    check((steeringPct(kSteeringCentre - 100, ok) == 0) && ok, "steering: a little off the centre is the dead band");
    const int halfRight = steeringPct((kSteeringCentre + kSteeringRightEnd) / 2, ok);
    check((halfRight >= 49) && (halfRight <= 51), "steering: half way to the right reads about +50");
    const int halfLeft = steeringPct((kSteeringCentre + kSteeringLeftEnd) / 2, ok);
    check((halfLeft <= -49) && (halfLeft >= -51), "steering: half way to the left reads about -50 (each side has its own scale)");
    steeringPct(4800, ok);
    check(!ok, "steering: 0.6 V, what a wire off reads, is out of range and is not steering");
    check((steeringPct(0, ok) == 0) && !ok, "steering: zero volts is out of range");
    check((steeringPct(5318, ok) == 100) && ok, "steering: past the right end (1258 counts) stays at +100");
    check((steeringPct(kSteeringLeftEnd + 2110, ok) == -100) && ok, "steering: past the left end (2110 counts) stays at -100");
    check((steeringPct(kSteeringWireOff, ok) == 100) && ok, "steering: the wire-off limit itself is still a reading");
}

void testJoystick()
{
    constexpr int kRestX = 1925;
    constexpr int kRestY = 1855;
    Joystick stick;
    uint32_t now = 1000;
    /* Holds a reading for `ms` in steps of 10 ms and collects the pushes given. */
    const auto hold = [&](int x, int y, uint32_t ms, int& pushes, JoyPush& last) {
        for (uint32_t t = 0; t <= ms; t += 10) {
            const JoyPush p = stick.update(x, y, now + t);
            if (p != JoyPush::None) {
                ++pushes;
                last = p;
            }
        }
        now += ms + 10;
    };
    int pushes = 0;
    JoyPush last = JoyPush::None;
    hold(kRestX, kRestY, 500, pushes, last);
    check(pushes == 0, "joystick: at rest there is no push");
    hold(4095, kRestY, 1000, pushes, last);
    check((pushes == 1) && (last == JoyPush::LeftBlinker), "joystick: X pushed high is one push, the left blinker, however long it is held");
    hold(kRestX, kRestY, 100, pushes, last);
    pushes = 0;
    hold(0, kRestY, 500, pushes, last);
    check((pushes == 1) && (last == JoyPush::RightBlinker), "joystick: X pushed low is the right blinker");
    hold(kRestX, kRestY, 100, pushes, last);
    pushes = 0;
    hold(kRestX, 4095, 500, pushes, last);
    check((pushes == 1) && (last == JoyPush::LowBeam), "joystick: Y pushed high is the low beam");
    hold(kRestX, kRestY, 100, pushes, last);
    pushes = 0;
    hold(kRestX, 0, 500, pushes, last);
    check((pushes == 1) && (last == JoyPush::HighBeam), "joystick: Y pushed low is the high beam");
    hold(kRestX, kRestY, 100, pushes, last);
    pushes = 0;
    hold(4095, kRestY, 20, pushes, last);
    hold(kRestX, kRestY, 100, pushes, last);
    check(pushes == 0, "joystick: a glitch shorter than the hold time is no push");
    pushes = 0;
    hold(4095, 4095, 500, pushes, last);
    check(pushes == 0, "joystick: both axes pushed at once (a diagonal, or a stick not connected) is no push");
    hold(kRestX, kRestY, 100, pushes, last);
    pushes = 0;
    hold(4095, kRestY, 200, pushes, last);
    hold(2700, kRestY, 200, pushes, last);   // part of the way back, still beyond the rest band
    hold(4095, kRestY, 200, pushes, last);
    check(pushes == 1, "joystick: a movement is over only when the stick is back at rest, so a stick not let go gives no second push");
    hold(kRestX, kRestY, 100, pushes, last);
    hold(4095, kRestY, 200, pushes, last);
    check(pushes == 2, "joystick: after the rest, the same push counts again");
    /* held(): the zone the stick is in, for as long as it is there */
    hold(kRestX, kRestY, 100, pushes, last);
    check(stick.held() == JoyPush::None, "joystick: at rest nothing is held");
    stick.update(kRestX, 0, now);
    check(stick.held() == JoyPush::None, "joystick: a stick only just pulled back is not held yet");
    for (uint32_t t = 10; t <= 300; t += 10) {
        stick.update(kRestX, 0, now + t);
    }
    check(stick.held() == JoyPush::HighBeam, "joystick: pulled back and kept there, the high beam is held, long after the push was given");
    stick.update(kRestX, kRestY, now + 400);
    check(stick.held() == JoyPush::None, "joystick: let go, nothing is held");
    now += 500;
}

void testTrim()
{
    bool ok = false;
    check((trimPct(kTrimCentre, ok) == 0) && ok, "trim: the centre reads zero");
    check((trimPct(kTrimRightEnd, ok) == 100) && ok, "trim: full right reads +100");
    check((trimPct(kTrimLeftEnd, ok) == -100) && ok, "trim: full left reads -100");
    check((trimPct(kTrimCentre + 120, ok) == 0) && ok, "trim: a little off the centre is the dead band");
    const int half = trimPct((kTrimCentre + kTrimRightEnd) / 2, ok);
    check((half >= 49) && (half <= 51), "trim: half way to the right reads about +50");
    check((trimPct(26400, ok) == 100) && ok, "trim: the rail, the most the potentiometer gives, is full right (it is the trim, not a fault)");
    check((trimPct(0, ok) == -100) && ok, "trim: zero volts is full left");
    check((trimPct(kTrimCentre - 300, ok) == 0) && ok, "trim: 2 % of the travel from its rest is the dead band");
}

void testPedal()
{
    bool ok = false;
    int throttle = 0;
    int brake = 0;
    pedalPct(kPedalRest, throttle, brake, ok);
    check(ok && (throttle == 0) && (brake == 0), "pedal: the rest asks for nothing");
    pedalPct(kThrottleEnd, throttle, brake, ok);
    check(ok && (throttle == 100) && (brake == 0), "pedal: the throttle end reads 100 % throttle");
    pedalPct(kBrakeEnd, throttle, brake, ok);
    check(ok && (throttle == 0) && (brake == 100), "pedal: the brake end reads 100 % brake");
    pedalPct(kPedalRest - 50, throttle, brake, ok);
    check(ok && (throttle == 0) && (brake == 0), "pedal: a hair off the rest is the dead band");
    pedalPct((kPedalRest + kThrottleEnd) / 2, throttle, brake, ok);
    check(ok && (throttle >= 49) && (throttle <= 51), "pedal: half way to the throttle reads about 50 %");
    pedalPct(4800, throttle, brake, ok);
    check(!ok && (throttle == 0) && (brake == 0), "pedal: a reading of a wire off is no throttle and no brake");
    pedalPct(kThrottleEnd - 100, throttle, brake, ok);
    check(ok && (throttle == 100), "pedal: a little beyond the end still reads full");
}

void testGear()
{
    bool ok = false;
    const char names[4] = {'P', 'R', 'N', 'D'};
    bool all = true;
    for (size_t i = 0; i < 4; ++i) {
        all = all && (gearOf(kGearLevels[i], ok) == names[i]) && ok;
    }
    check(all, "gear: each measured level reads its own gear");
    bool noGap = true;
    char previous = 'P';
    bool backwards = false;
    for (int raw = kGearLevels.front(); raw <= kGearLevels.back(); ++raw) {   // the whole span, one count at a time
        const char g = gearOf(raw, ok);
        noGap = noGap && ok;
        backwards = backwards || ((previous == 'R') && (g == 'P')) || ((previous == 'N') && (g == 'R')) || ((previous == 'D') && (g == 'N'));
        previous = g;
    }
    check(noGap && !backwards, "gear: every reading between P and D is one of the four, in order, with no gap");
    gearOf(kGearLevels.back() + kSpanMargin + 1, ok);
    check(!ok, "gear: beyond the lever's span is out of range");
    gearOf(4800, ok);
    check(!ok, "gear: a wire off is out of range");
    check((gearOf(kGearLevels.front() - 100, ok) == 'P') && ok, "gear: a little before P is still P");

    GearSelector selector;
    uint32_t now = 1000;
    auto hold = [&](int raw, uint32_t ms, bool fresh) {
        for (uint32_t t = 0; t < ms; t += 10) {
            now += 10;
            selector.update(raw, fresh, now);
        }
    };
    hold(kGearLevels[0], 500, true);
    check(selector.gear() == 'P', "selector: in P stays P");
    hold(kGearLevels[1], 100, true);
    check(selector.gear() == 'P', "selector: a reading in R for less than the hold time changes nothing");
    hold(kGearLevels[0], 100, true);
    hold(kGearLevels[1], 100, true);
    hold(kGearLevels[0], 100, true);
    check(selector.gear() == 'P', "selector: a flicker between P and R does not leave P");
    hold(kGearLevels[1], 300, true);
    check(selector.gear() == 'R', "selector: held in R, the gear becomes R");
    hold(4800, 1000, true);
    check(selector.gear() == 'R', "selector: a reading out of range keeps the gear");
    hold(kGearLevels[3], 1000, false);
    check(selector.gear() == 'R', "selector: a reading not fresh keeps the gear");
    hold(kGearLevels[3], 300, true);
    check(selector.gear() == 'D', "selector: held in D, the gear becomes D");
}

void testAverage()
{
    Average average;
    check(!average.full(), "average: not valid before it has its readings");
    for (size_t i = 0; i < kAverageSamples; ++i) {
        average.add(1000);
    }
    check(average.full() && (average.value() == 1000), "average: a steady input averages to itself");
    average.add(9000);
    check(average.value() == 1000 + (8000 / static_cast<int>(kAverageSamples)), "average: one stray reading moves it by one share");
    for (size_t i = 0; i < kAverageSamples; ++i) {
        average.add(2000);
    }
    check(average.value() == 2000, "average: only the last readings count");
    bool ok = false;
    Average spike;
    for (size_t i = 0; i < kAverageSamples; ++i) {
        spike.add(kGearLevels[0]);
    }
    spike.add(kGearLevels[3]);
    gearOf(spike.value(), ok);
    check(gearOf(spike.value(), ok) == 'P', "average: one stray reading at D, among the readings of P, is still P");
}

}  // namespace

void testLink()
{
    LinkWatch watch;
    check(watch.state(1000) == LinkState::None, "link: nothing heard yet is none");
    watch.heardCore(1000);
    check(watch.state(1100) == LinkState::None, "link: the core alone, without the vehicle, is none");
    watch.heardVehicle(1100);
    check(watch.state(1200) == LinkState::Full, "link: the vehicle and the core heard, full");
    check(watch.state(1100 + LinkWatch::kHeardMs - 1) == LinkState::Direct, "link: the core 500 ms old is no longer heard, the vehicle is: direct");
    check(watch.state(1100 + LinkWatch::kHeardMs) == LinkState::None, "link: both silent for the time, none again");
    LinkWatch direct;
    direct.heardVehicle(5000);
    check(direct.state(5100) == LinkState::Direct, "link: the vehicle alone is direct");
    LinkWatch wrap;
    wrap.heardVehicle(0xFFFFFF00U);
    wrap.heardCore(0xFFFFFF10U);
    check(wrap.state(0x00000020U) == LinkState::Full, "link: the millisecond clock wrapping does not lose the link");
}

void testLedColours()
{
    constexpr uint8_t kMax = 64;
    const LedDuty none = ledDutyForState(LinkState::None, kMax);
    const LedDuty direct = ledDutyForState(LinkState::Direct, kMax);
    const LedDuty full = ledDutyForState(LinkState::Full, kMax);
    check((none.red == kMax) && (none.green == 0) && (none.blue == 0), "LED: no link is red alone");
    check((full.red == 0) && (full.green == kMax) && (full.blue == 0), "LED: full link is green alone");
    check((direct.red == kMax) && (direct.green > 0) && (direct.green < kMax) && (direct.blue == 0), "LED: direct is red with some green, yellow");
    check((none.blue == 0) && (direct.blue == 0) && (full.blue == 0), "LED: blue is never used");
}

int main()
{
    testSteering();
    testJoystick();
    testTrim();
    testPedal();
    testGear();
    testAverage();
    testLink();
    testLedColours();
    std::cout << ((failures == 0) ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return (failures == 0) ? 0 : 1;
}
