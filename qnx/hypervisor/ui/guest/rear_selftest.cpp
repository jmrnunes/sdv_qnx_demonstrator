/* Native test of the rear-steering mode (rear_app.hpp; C++17): the law, the damper, the switch and slider only in P, and one request per motion sample.
 *   rear_selftest     prints PASS or FAIL for each check, exits 1 on any failure */
#include <cstdint>
#include <cstdlib>
#include <iostream>

#include "rear_app.hpp"

using sdv::ui::RearApp;
using sdv::ui::RearData;
using sdv::ui::rearAngleDeciDeg;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    if (!ok) {
        ++failures;
    }
}

RearData sample(unsigned gear, int frontDeciDeg, std::uint32_t counter, unsigned speedKmh)
{
    RearData d;
    d.current = true;
    d.gear = gear;
    d.frontDeciDeg = frontDeciDeg;
    d.motionCounter = counter;
    d.speedCurrent = true;
    d.speedKmh = speedKmh;
    return d;
}

void press(RearApp& app, int x, int y)
{
    static_cast<void>(app.touchDown(x, y));
    app.touchUp();
}

void testLaw()
{
    check((rearAngleDeciDeg(200, 0.0, 100) == -200) && (rearAngleDeciDeg(200, 20.0, 100) == -200) && (rearAngleDeciDeg(-200, 25.0, 100) == 200),
          "law: up to 25 km/h the rear steers opposite, as much as the front at 100 %");
    check(rearAngleDeciDeg(200, 32.5, 100) == -100, "law: at 32.5 km/h, halfway through the fade, half");
    check((rearAngleDeciDeg(200, 40.0, 100) == 0) && (rearAngleDeciDeg(200, 50.0, 100) == 0), "law: from 40 km/h, none");
    check((rearAngleDeciDeg(300, 10.0, 33) == -99) && (rearAngleDeciDeg(300, 10.0, 10) == -99) && (rearAngleDeciDeg(300, 10.0, 150) == -300),
          "law: the share is a third at least and the front angle at most");
}

void testApp()
{
    RearApp app;
    app.setData(sample('D', 100, 1U, 10U));
    press(app, RearApp::kSwitchX + 10, RearApp::kSwitchY + 10);
    check(!app.on() && !app.settable(), "app: in D it cannot be switched on");
    app.setData(sample('P', 100, 2U, 0U));
    press(app, RearApp::kSwitchX + 10, RearApp::kSwitchY + 10);
    check(app.on(), "app: in P it can");
    press(app, RearApp::kSliderX, RearApp::kSliderY + 10);
    check(app.sharePct() == 33, "app: the slider's left end is a third");
    static_cast<void>(app.touchDown(RearApp::kSliderX + (RearApp::kSliderW / 2), RearApp::kSliderY + 10));
    app.touchMove(RearApp::kSliderX + RearApp::kSliderW + 50, RearApp::kSliderY + 10);
    app.touchUp();
    check(app.sharePct() == 100, "app: dragged past its right end, the front angle itself");

    std::int16_t angle = 0;
    std::uint32_t counter = 0U;
    check(!app.takeRequest(angle, counter), "app: nothing is sent before a speed has been heard");
    app.tick(0.0, 0.033);
    check(app.takeRequest(angle, counter) && (angle == -100) && (counter == 2U), "app: then the sample is answered by the law");
    check(!app.takeRequest(angle, counter), "app: once per sample");
    app.setData(sample('P', 160, 2U, 0U));
    check(app.takeRequest(angle, counter) && (angle == -160) && (counter == 2U) && !app.takeRequest(angle, counter),
          "app: a new front angle is answered at once, with the same sample, and once");

    app.setData(sample('D', 100, 3U, 0U));
    press(app, RearApp::kSwitchX + 10, RearApp::kSwitchY + 10);
    press(app, RearApp::kSliderX, RearApp::kSliderY + 10);
    check(app.on() && (app.sharePct() == 100), "app: in D the switch and the slider do nothing");

    app.setData(sample('D', 100, 4U, 40U));   // a jump of the speed from 0 to 40 km/h
    app.tick(0.033, 0.033);
    const bool damped = app.takeRequest(angle, counter) && (angle < -90);
    double t = 0.033;
    for (std::uint32_t k = 5U; k < 5U + 60U; ++k) {   // two seconds at 30 samples a second
        t += 0.033;
        app.setData(sample('D', 100, k, 40U));
        app.tick(t, 0.033);
    }
    const bool settles = app.takeRequest(angle, counter) && (app.dampedKmh() > 38.0) && (angle > -10);
    check(damped && settles, "app: a jump of the speed reaches the rear only through the damper");

    app.setData(RearData{});
    app.tick(t + 0.033, 0.033);
    app.setData(sample('D', 100, 99U, 50U));
    app.tick(t + 0.066, 0.033);
    check(app.takeRequest(angle, counter) && (angle == 0), "app: after a loss of data the damper starts again from the speed heard, not from 0");

    app.setData(sample('P', 100, 100U, 0U));
    press(app, RearApp::kSwitchX + 10, RearApp::kSwitchY + 10);
    app.setData(sample('P', 100, 101U, 0U));
    app.tick(t + 0.1, 0.033);
    check(!app.on() && !app.takeRequest(angle, counter), "app: switched off in P, it sends nothing");
}

}  // namespace

int main()
{
    testLaw();
    testApp();
    std::cout << ((failures == 0) ? "all checks passed" : "SOME CHECKS FAILED") << '\n';
    return (failures == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
