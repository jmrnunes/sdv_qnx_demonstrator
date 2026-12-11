/* Native self test of the guest's user interface (run on the laptop; C++17, docs/studies/S12): draws a scene of the infotainment into a PPM
 * file so that it can be looked at without the Pi, and compares nothing by itself: the files are compared with the ones the C version
 * drew (tools in docs/studies/S12).
 *   selftest out.ppm [scene]
 * Scenes: 0 home, 1 music playing (list with the real track as first entry, bars from a made-up test spectrum), 2 music scrolled, 3 open-applications list, 4 attitude application, 5 touch sequence (music, scroll, tap,
 * knob, hazard, open applications, back), 17 to 19 cruise control (home screen while on, its view counting a new speed, downhill), 20 and 21 rear steering
 * (on in P, applied; in D at 30 km/h, settings greyed), 22 the hazard button through the core (checks: prints PASS or FAIL, exits 1 on a failure), 6 to 11 attitude (aircraft calm, yellow, red; raw calm, yellow, red), 12 attitude mode switch by touch, 13 closing the music card stops the music, 14 music with the real track selected. */
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <cmath>
#include <vector>

#include "infotainment.hpp"

using sdv::ui::AppId;
using sdv::ui::AttitudeData;
using sdv::ui::AttitudeMode;
using sdv::ui::Canvas;
using sdv::ui::Infotainment;
using sdv::ui::TouchPhase;

namespace {

constexpr int kMusic = static_cast<int>(AppId::Music);
constexpr int kAttitude = static_cast<int>(AppId::Attitude);
constexpr int kClimate = static_cast<int>(AppId::Climate);

void press(Infotainment& s, int x, int y)
{
    s.touch(x, y, TouchPhase::Down);
    s.touch(x, y, TouchPhase::Up);
}

/* A test spectrum for the bars (a falling shape with some ripple) and, if `real`, the track's information as the program sets it from the file.
 * The bars follow the levels over a tick, so one long tick makes them reach it. */
void showSound(sdv::ui::Infotainment& s, bool real)
{
    sdv::ui::Spectrum levels{};
    for (std::size_t i = 0U; i < levels.size(); ++i) {
        const double k = static_cast<double>(i) / static_cast<double>(levels.size() - 1U);
        levels[i] = static_cast<float>(0.85 - (0.45 * k) - (0.2 * std::fabs(std::sin(static_cast<double>(i) * 0.9))));
    }
    s.music().setSpectrum(levels);
    if (real) {
        s.music().setTrackInfo("Half time ascent", 189.79, "MP3, 44.1 kHz, stereo");
    }
    s.music().tick(0.0, 1.0);
}

void touchSequence(Infotainment& s)
{
    namespace ui = sdv::ui;
    press(s, Infotainment::slotX(kMusic) + 50, ui::kBarY + 40);
    s.touch(300, 500, TouchPhase::Down);
    for (int y = 500; y > 250; y -= 25) {
        s.touch(300, y, TouchPhase::Move);
    }
    s.touch(300, 250, TouchPhase::Up);   // a drag: scrolls, selects nothing
    std::cerr << "after drag: scroll " << static_cast<int>(s.music().scroll()) << " track " << s.track() << " playing " << s.playing() << '\n';
    press(s, 300, 200);                  // a tap
    std::cerr << "after tap: track " << s.track() << " playing " << s.playing() << '\n';
    s.touch(60, 78 - 40, TouchPhase::Down);
    s.touch(60 + 40, 78, TouchPhase::Move);
    s.touch(60 + 40, 78, TouchPhase::Up);   // the knob: top, then right
    std::cerr << "after knob: volume " << s.volume() << '\n';
    press(s, 60, 700);
    showSound(s, false);
    std::cerr << "after hazard press: on " << s.hazardOn() << '\n';
    press(s, Infotainment::slotX(kClimate) + 50, ui::kBarY + 40);
    press(s, 60, ui::kColumnIconY[2]);
    std::cerr << "after open-apps press: switcher " << s.switcherShown() << " cur " << s.current() << " open music " << s.isOpen(kMusic) << " climate " << s.isOpen(kClimate) << '\n';
    press(s, 60, ui::kColumnIconY[1]);
    std::cerr << "after back: switcher " << s.switcherShown() << " cur " << s.current() << '\n';
    press(s, 60, ui::kColumnIconY[1]);
    std::cerr << "after back again: cur " << s.current() << '\n';
    s.show(kMusic);
}

/* Playing music keeps playing when the user goes home, and stops when its card is closed in the list of open applications. */
void closeStopsMusic(Infotainment& s)
{
    namespace ui = sdv::ui;
    press(s, Infotainment::slotX(kMusic) + 50, ui::kBarY + 40);
    press(s, ui::kPlayCx, ui::kPlayCy);
    std::cerr << "music opened and started: playing " << s.playing() << '\n';
    press(s, 60, ui::kColumnIconY[0]);
    std::cerr << "after home: playing " << s.playing() << " (keeps playing)\n";
    press(s, 60, ui::kColumnIconY[2]);
    press(s, ui::kAreaX + 60 + ui::kCardW - 28, ui::kCardY + 28);
    std::cerr << "after closing the card: playing " << s.playing() << " open music " << s.isOpen(kMusic) << '\n';
}

void attitudeSwitch(Infotainment& s)
{
    namespace ui = sdv::ui;
    press(s, Infotainment::slotX(kAttitude) + 50, ui::kBarY + 40);
    std::cerr << "attitude opened: cur " << s.current() << " mode " << static_cast<int>(s.attitude().mode()) << '\n';
    press(s, 1000 + 250 - 20, 20 + 20);
    std::cerr << "right half touched: mode " << static_cast<int>(s.attitude().mode()) << '\n';
    press(s, 1000 + 20, 20 + 20);
    std::cerr << "left half touched: mode " << static_cast<int>(s.attitude().mode()) << '\n';
}

#ifdef SDV_LOG_APP
/* A made-up record with a line of every kind. */
void logScene(Infotainment& s, bool back)
{
    struct Made {
        std::uint32_t level;
        const char* text;
    };
    const Made made[] = {{SHM_LOG_PLAIN, "attached: region version 9"},
                         {SHM_LOG_INJECTED, "TEST 4  Vehicle silent"},
                         {SHM_LOG_INJECTED, "    injected: no vehicle frames, 3 s"},
                         {SHM_LOG_REACTION, "vehicle state lost (520 ms old)"},
                         {SHM_LOG_REACTION, "safety core: SAFE STATE (vehicle stale)"},
                         {SHM_LOG_RECOVERY, "vehicle state back"},
                         {SHM_LOG_RECOVERY, "safety core: normal again"},
                         {SHM_LOG_PLAIN, "test 4 ended"},
                         {SHM_LOG_FLAW, "FLAW  core stalled: no command written for 260 ms (the core writes one every 30 ms)"}};
    sdv::ui::LogBook& book = s.logs().book();
    for (std::uint32_t n = 1U; n <= 45U; ++n) {
        const Made& m = made[(n - 1U) % (sizeof(made) / sizeof(made[0]))];
        sdv::ui::LogLine& line = book.lines[n - 1U];
        line.number = n;
        line.level = m.level;
        line.timeMs = 61000U + (n * 437U);
        for (std::size_t i = 0U; (m.text[i] != '\0') && (i < (line.text.size() - 1U)); ++i) {
            line.text[i] = m.text[i];
        }
    }
    book.count = 45U;
    book.test = 4U;
    book.heard = true;
    s.show(static_cast<int>(AppId::Logs));
    s.setOpen(static_cast<int>(AppId::Logs), true);
    s.tick(0.0, 0.03);
    if (back) {
        s.touch(600, 200, TouchPhase::Down);
        s.touch(600, 200 + (10 * sdv::ui::kLogRowHeight), TouchPhase::Move);
        s.touch(600, 200 + (10 * sdv::ui::kLogRowHeight), TouchPhase::Up);
        std::cerr << "after a drag of ten rows: scrolled back " << s.logs().scrolledBack() << '\n';
        book.count = 46U;
        sdv::ui::LogLine& fresh = book.lines[45U];
        fresh.number = 46U;
        s.tick(0.1, 0.03);
        std::cerr << "after a new line: scrolled back " << s.logs().scrolledBack() << '\n';
    }
}
#endif

}  // namespace

int main(int argc, char** argv)
{
    if (argc < 2) {
        return 2;
    }
    const int scene = (argc > 2) ? std::atoi(argv[2]) : 0;
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(sdv::ui::kWidth) * static_cast<std::size_t>(sdv::ui::kHeight), 0U);
    const Canvas canvas(pixels.data(), sdv::ui::kWidth, sdv::ui::kHeight, sdv::ui::kWidth);

    Infotainment s;
    if (!s.init()) {
        std::cerr << "selftest: a font could not be baked\n";
        return 1;
    }
    s.setVolume(0.5);
    s.setTime(7.3);
    s.drawBackground(canvas);
    if ((scene == 1) || (scene == 2)) {
        s.show(kMusic);
        s.setOpen(kMusic, true);
        s.music().setPlaying(true);
        s.music().setTrack(2);
        showSound(s, true);
        s.setVolume(0.85);
        s.setHazard(true);
        if (scene == 2) {
            s.music().setScroll(300.0);
        }
    }
    if (scene == 3) {
        s.setOpen(kMusic, true);
        s.setOpen(kAttitude, true);
        s.setOpen(kClimate, true);
        s.show(kAttitude);
        s.setSwitcher(true);
        s.setVolume(0.15);
    }
    if (scene == 4) {
        s.show(kAttitude);
        s.setOpen(kAttitude, true);
        s.setVolume(0.6);
    }
    if ((scene >= 6) && (scene <= 11)) {   // the attitude application
        s.show(kAttitude);
        s.setOpen(kAttitude, true);
        s.attitude().setMode((scene >= 9) ? AttitudeMode::Raw : AttitudeMode::Aircraft);
        const int level = (scene - 6) % 3;
        AttitudeData a;
        a.heading = 247.0;
        a.lateral = 0.18;
        a.longitudinal = -0.12;
        a.pitch = (level == 0) ? 7.5 : ((level == 1) ? 33.0 : -22.0);
        a.roll = (level == 0) ? -12.4 : ((level == 1) ? -36.0 : 47.0);
        s.attitude().setData(a);
    }
    if (scene == 12) {
        attitudeSwitch(s);
    }
    if (scene == 5) {
        touchSequence(s);
    }
    if (scene == 13) {
        closeStopsMusic(s);
    }
#ifdef SDV_LOG_APP
    if ((scene == 15) || (scene == 16)) {   // the Logs application: following the record, and scrolled back
        logScene(s, scene == 16);
    }
#endif
    if ((scene >= 17) && (scene <= 19)) {   // cruise control: its button on the home screen while on, its view while a new speed is counted, and while charging
        sdv::ui::CruiseData cruise;
        cruise.current = true;
        cruise.speedKmh = 40U;
        cruise.active = true;
        cruise.setKmh = 40U;
        cruise.targetKmh = 40U;
        cruise.flags = (scene == 19) ? 0x04U : 0U;
        s.cruise().setData(cruise);
        if (scene >= 18) {
            press(s, Infotainment::kCruiseIconX, Infotainment::kCruiseIconY);
        }
        if (scene == 18) {
            press(s, sdv::ui::CruiseApp::kArrowX + 40, sdv::ui::CruiseApp::kUpY + 40);
        }
    }
    if ((scene == 20) || (scene == 21)) {   // rear steering: switched on and set in P, then (21) driving at 30 km/h
        constexpr int kRear = static_cast<int>(AppId::RearSteering);
        sdv::ui::RearData rear;
        rear.current = true;
        rear.gear = 'P';
        rear.frontDeciDeg = 150;
        rear.motionCounter = 1U;
        rear.speedCurrent = true;
        press(s, Infotainment::slotX(kRear) + 50, sdv::ui::kBarY + 40);
        s.rear().setData(rear);
        press(s, sdv::ui::RearApp::kSwitchX + 20, sdv::ui::RearApp::kSwitchY + 20);
        press(s, sdv::ui::RearApp::kSliderX + ((2 * sdv::ui::RearApp::kSliderW) / 3), sdv::ui::RearApp::kSliderY + 20);
        if (scene == 21) {
            rear.gear = 'D';
            rear.speedKmh = 30U;
        }
        rear.applying = true;
        rear.appliedDeciDeg = sdv::ui::rearAngleDeciDeg(rear.frontDeciDeg, static_cast<double>(rear.speedKmh), s.rear().sharePct());
        rear.ageMs = 64U;
        s.rear().setData(rear);
        s.rear().tick(0.0, 0.033);
        std::cerr << "rear steering: on " << s.rear().on() << " share " << s.rear().sharePct() << " % applied " << rear.appliedDeciDeg << '\n';
    }
    bool hazardFailed = false;
    if (scene == 22) {   // the hazard button: a press asks for the opposite of what is shown, and what is shown is what the core commands while known
        std::uint32_t word = 0U;
        const auto checkHazard = [&](bool good, const char* what) {
            std::cerr << (good ? "PASS  " : "FAIL  ") << what << '\n';
            hazardFailed = hazardFailed || !good;
        };
        checkHazard(!s.takeHazardRequest(word) && !s.hazardOn(), "hazard: nothing asked before a press");
        press(s, 60, sdv::ui::kHazardCy);
        checkHazard(s.takeHazardRequest(word) && (word == 0x00010001U) && !s.takeHazardRequest(word), "hazard: a press asks for on, once, numbered 1");
        checkHazard(s.hazardOn(), "hazard: without the core's lights known it shows its own state");
        s.setHazardLit(true, false);
        checkHazard(!s.hazardOn(), "hazard: with the core's lights known it shows what the core commands (here: not lit)");
        press(s, 60, sdv::ui::kHazardCy);
        checkHazard(s.takeHazardRequest(word) && (word == 0x00020001U), "hazard: a press asks for the opposite of what is shown");
        s.setHazardLit(true, true);
        press(s, 60, sdv::ui::kHazardCy);
        checkHazard(s.takeHazardRequest(word) && (word == 0x00030000U) && s.hazardOn(), "hazard: lit by the core, a press asks for off; shown lit until the core lets go");
    }
    if (scene == 14) {   // the real track is selected and plays
        s.show(kMusic);
        s.setOpen(kMusic, true);
        s.music().setPlaying(true);
        s.music().setTrack(0);
        showSound(s, true);
    }
    s.draw(canvas);

    std::ofstream out(argv[1], std::ios::binary);
    out << "P6\n" << sdv::ui::kWidth << ' ' << sdv::ui::kHeight << "\n255\n";
    for (const std::uint32_t p : pixels) {   // 0xAARRGGBB
        const char rgbBytes[3] = {static_cast<char>((p >> 16U) & 255U), static_cast<char>((p >> 8U) & 255U), static_cast<char>(p & 255U)};
        out.write(rgbBytes, 3);
    }
    return (out.good() && !hazardFailed) ? 0 : 1;
}
