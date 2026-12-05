/* Native test of the vehicle's fuel gauge (run on the laptop; C++17): src/battery_gauge.hpp. */
#include <iostream>

#include "battery_gauge.hpp"

namespace {

using namespace sdv::vehicle;

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    failures += ok ? 0 : 1;
}

/* A gauge read once a second, as the vehicle does. */
struct Bench {
    BatteryGauge gauge{};
    uint32_t nowMs = 0;
    void hold(float volts, uint32_t seconds)
    {
        for (uint32_t i = 0; i < seconds; ++i) {
            nowMs += 1000;
            gauge.reading(volts, nowMs);
        }
    }
};

float voltsAt(float pct) { return kGaugeEmptyV + ((kGaugeFullV - kGaugeEmptyV) * pct / 100.0F); }

void testGauge()
{
    Bench full;
    full.hold(8.4F, 1);
    check(full.gauge.present() && (full.gauge.percent() == 100) && (full.gauge.stage() == BatteryStage::Normal), "the first reading sets the gauge at once");
    full.hold(8.2F, 1);
    check(full.gauge.percent() >= 98, "a short dip hardly moves it");
    full.hold(8.4F, 120);
    check(full.gauge.percent() == 100, "full again reads 100");

    Bench still;
    still.hold(voltsAt(50.0F), 5);
    bool moved = false;
    for (int i = 0; i < 100; ++i) {
        still.hold(voltsAt(((i % 2) == 0) ? 49.2F : 50.8F), 1);
        moved = moved || (still.gauge.percent() != 50);
    }
    check(!moved, "a reading that wavers by less than a percent leaves the gauge still");

    Bench sag;
    sag.hold(7.6F, 30);
    sag.hold(6.5F, 3);
    check(sag.gauge.stage() == BatteryStage::Normal, "three seconds far below empty under a load: nothing is taken away");
}

void testStages()
{
    Bench low;
    low.hold(voltsAt(18.0F), 5);
    check(low.gauge.stage() == BatteryStage::Normal, "a stage is not entered at once");
    low.hold(voltsAt(18.0F), 2);
    check((low.gauge.stage() == BatteryStage::Low) && (low.gauge.allowedThrottle(100) == 100), "18 %: low, the throttle untouched");
    low.hold(voltsAt(22.0F), 200);
    check(low.gauge.stage() == BatteryStage::Low, "a little back above 20 %: still low");
    low.hold(voltsAt(30.0F), 200);
    check(low.gauge.stage() == BatteryStage::Normal, "well above: normal again");

    Bench limited;
    limited.hold(voltsAt(8.0F), 10);
    check((limited.gauge.stage() == BatteryStage::Limited) && (limited.gauge.allowedThrottle(100) == kLimitedThrottlePct) && (limited.gauge.allowedThrottle(15) == 15),
          "8 %: the throttle is capped, a smaller demand passes");

    Bench empty;
    empty.hold(6.75F, 10);
    check((empty.gauge.stage() == BatteryStage::Empty) && empty.gauge.latched() && (empty.gauge.percent() == 0) && (empty.gauge.allowedThrottle(100) == 0), "below 6.8 V: empty, no throttle");
    empty.hold(7.8F, 300);
    check((empty.gauge.stage() == BatteryStage::Empty) && (empty.gauge.percent() == 0), "the voltage recovering does not end it");
    empty.hold(0.0F, 2);
    empty.hold(8.4F, 10);
    check(empty.gauge.stage() == BatteryStage::Empty, "nor does a pack taken off and put on without a restart");

    Bench slow;
    for (int i = 0; i <= 600; ++i) {
        slow.hold(7.5F - (0.0015F * static_cast<float>(i)), 1);
    }
    check(slow.gauge.stage() == BatteryStage::Empty, "a slow discharge runs through to empty");
}

void testRestart()
{
    Bench recovered{BatteryGauge{true}};
    recovered.hold(7.9F, 1);
    check(!recovered.gauge.latched() && (recovered.gauge.stage() == BatteryStage::Normal) && (recovered.gauge.percent() == 69), "restarted with a recovered pack: it drives again");

    Bench tired{BatteryGauge{true}};
    tired.hold(7.1F, 30);
    check(tired.gauge.latched() && (tired.gauge.percent() == 0), "restarted with a pack under 7.2 V: still empty");

    Bench usb{BatteryGauge{true}};
    usb.hold(0.0F, 5);
    const bool kept = !usb.gauge.present() && usb.gauge.latched();
    usb.hold(8.0F, 1);
    check(kept && !usb.gauge.latched(), "restarted without a pack: decided when one appears");

    Bench removed;
    removed.hold(voltsAt(8.0F), 10);
    removed.hold(0.0F, 1);
    check(!removed.gauge.present() && (removed.gauge.stage() == BatteryStage::Normal), "no pack: no limit left over");
}

}  // namespace

int main()
{
    testGauge();
    testStages();
    testRestart();
    std::cout << ((failures == 0) ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return (failures == 0) ? 0 : 1;
}
