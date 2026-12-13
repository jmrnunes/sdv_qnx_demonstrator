/* See cluster_scene.hpp. A conversion of the C version (ui/cluster_ui.h) with the same drawing; the self test compares the pictures. */
#include "cluster_scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

#include "../common/text.hpp"
#include "font_data.h"   // roboto_regular[] and roboto_medium[], made by build_ui.sh from third_party/

namespace sdv::cluster {

using sdv::ui::Canvas;
using sdv::ui::Colour;
using sdv::ui::kPi;
using sdv::ui::rgb;

namespace {

constexpr Colour kBlack = rgb(0U, 0U, 0U);
constexpr Colour kWhite = rgb(236U, 241U, 247U);
constexpr Colour kDim = rgb(54U, 62U, 78U);
constexpr Colour kFaint = rgb(26U, 32U, 44U);
constexpr Colour kBlue = rgb(40U, 130U, 230U);
constexpr Colour kRed = rgb(232U, 34U, 44U);
constexpr Colour kAmber = rgb(255U, 196U, 0U);          // the warning yellow
constexpr Colour kLabel = rgb(150U, 162U, 184U);        // captions: readable on the panel
constexpr Colour kGreen = rgb(120U, 235U, 40U);
constexpr Colour kOrange = rgb(255U, 132U, 40U);
constexpr Colour kNeedleBlue = rgb(110U, 185U, 255U);   // the speed needle: a light blue (the author's choice)
constexpr Colour kHighBeam = rgb(40U, 105U, 245U);

constexpr int kLeftCx = 196;
constexpr int kRightCx = 828;
constexpr int kCy = 250;
constexpr int kRadius = 168;
constexpr double kSweepStart = 135.0;
constexpr double kSweep = 270.0;

constexpr int kBarW = 190;
constexpr int kBarH = 14;

/* Side by side, centred on the point where the line through the middle of the gear selector (y = 446) meets the vertical line through
 * the middle of the left turn arrow (x = 320); the low beam on the left, the high beam (dark blue) on the right. */
constexpr int kBeamY = 446;
constexpr int kLowBeamX = 296;
constexpr int kHighBeamX = 344;

struct Point {
    float x;
    float y;
};

Point polar(int cx, int cy, double r, double deg) noexcept
{
    return Point{static_cast<float>(cx) + static_cast<float>(r * std::cos((deg * kPi) / 180.0)), static_cast<float>(cy) + static_cast<float>(r * std::sin((deg * kPi) / 180.0))};
}

void fillBar(const Canvas& f, int cx, int y, double pct, Colour c)
{
    const double clamped = (pct < 0.0) ? 0.0 : ((pct > 100.0) ? 100.0 : pct);
    const int w = static_cast<int>((static_cast<double>(kBarW) * clamped) / 100.0);
    f.rect(cx - (kBarW / 2), y, w, kBarH, c);
    f.rect(cx - (kBarW / 2), y, w, 3, rgb(255U, 255U, 255U));   // highlight line
}

void needle(const Canvas& f, int cx, int cy, double deg, Colour c)
{
    const Point a = polar(cx, cy, static_cast<double>(kRadius) * 0.55, deg);
    const Point b = polar(cx, cy, static_cast<double>(kRadius) * 0.90, deg);
    f.line(a.x, a.y, b.x, b.y, 11.0F, c, 0.16F);   // glow
    f.line(a.x, a.y, b.x, b.y, 6.0F, c, 0.30F);
    f.line(a.x, a.y, b.x, b.y, 3.0F, c, 1.0F);     // core
}

/* The warning icons: each drawn in colour c (dim when off, lit when on). */
void iconAbs(const Canvas& f, const sdv::ui::Font& font, int cx, int cy, Colour c)
{
    f.ring(cx, cy, 20.0F, 23.0F, 0.0F, 360.0F, c);
    f.ring(cx, cy, 27.0F, 29.0F, 40.0F, 140.0F, c);
    f.ring(cx, cy, 27.0F, 29.0F, 220.0F, 320.0F, c);
    font.drawCentered(f, static_cast<float>(cx), static_cast<float>(cy), c, "ABS");
}

void iconObstacle(const Canvas& f, const sdv::ui::Font& /*font*/, int cx, int cy, Colour c)
{
    const float x = static_cast<float>(cx);
    const float y = static_cast<float>(cy);
    f.triangle(x, y - 22.0F, x - 24.0F, y + 18.0F, x + 24.0F, y + 18.0F, c);
    f.triangle(x, y - 12.0F, x - 15.0F, y + 13.0F, x + 15.0F, y + 13.0F, kBlack);
    f.rect(cx - 2, cy - 4, 4, 11, c);
    f.rect(cx - 2, cy + 9, 4, 3, c);
}

void iconFault(const Canvas& f, const sdv::ui::Font& font, int cx, int cy, Colour c)
{
    f.frame(cx - 26, cy - 15, 52, 30, 3, c);
    font.drawCentered(f, static_cast<float>(cx), static_cast<float>(cy), c, "SYS");
}

void iconBrake(const Canvas& f, const sdv::ui::Font& font, int cx, int cy, Colour c)
{
    font.drawCentered(f, static_cast<float>(cx), static_cast<float>(cy), c, "BRAKE");
}

void iconBattery(const Canvas& f, const sdv::ui::Font& /*font*/, int cx, int cy, Colour c)
{
    f.frame(cx - 22, cy - 13, 44, 26, 3, c);
    f.rect(cx - 14, cy - 18, 8, 5, c);
    f.rect(cx + 8, cy - 18, 8, 5, c);
    f.rect(cx - 13, cy - 1, 10, 3, c);
    f.rect(cx + 5, cy - 1, 10, 3, c);
    f.rect(cx + 9, cy - 5, 3, 11, c);
}

void iconLink(const Canvas& f, const sdv::ui::Font& /*font*/, int cx, int cy, Colour c)
{
    f.frame(cx - 26, cy - 9, 28, 18, 3, c);
    f.frame(cx - 2, cy - 9, 28, 18, 3, c);
    f.rect(cx - 8, cy - 1, 16, 3, c);
}

/* Low beam: a lamp (half disc) with three beams sloping down to the left; drawn in colour c. */
void iconLowBeam(const Canvas& f, int cx, int cy, Colour c)
{
    f.ring(cx + 4, cy, 0.0F, 12.0F, 270.0F, 450.0F, c);
    for (int i = -1; i <= 1; ++i) {
        f.line(static_cast<float>(cx - 6), static_cast<float>(cy + (i * 9)), static_cast<float>(cx - 20), static_cast<float>(cy + (i * 9) + 6), 2.6F, c);
    }
}

/* High beam: the same lamp with four straight beams. */
void iconHighBeam(const Canvas& f, int cx, int cy, Colour c)
{
    f.ring(cx + 4, cy, 0.0F, 12.0F, 270.0F, 450.0F, c);
    for (int i = -2; i <= 1; ++i) {
        f.line(static_cast<float>(cx - 6), static_cast<float>(cy + (i * 7) + 3), static_cast<float>(cx - 20), static_cast<float>(cy + (i * 7) + 3), 2.6F, c);
    }
}

/* A safety function's telltale: its short name in a frame; struck through while it cannot act. */
void telltale(const Canvas& f, const sdv::ui::Font& font, int cx, int cy, const char* name, Colour c, bool struck)
{
    f.frame(cx - 28, cy - 14, 56, 28, 2, c);
    font.drawCentered(f, static_cast<float>(cx), static_cast<float>(cy), c, name);
    if (struck) {
        f.line(static_cast<float>(cx - 32), static_cast<float>(cy + 17), static_cast<float>(cx + 32), static_cast<float>(cy - 17), 3.0F, c);
    }
}

constexpr int kEmergencyX = 474;
constexpr int kStabilityX = 550;

constexpr std::array<char, 4> kGears{{'P', 'R', 'N', 'D'}};

float gearX(std::size_t i) noexcept { return 512.0F + ((static_cast<float>(i) - 1.5F) * 34.0F); }

}  // namespace

bool ClusterScene::init()
{
    bool ok = tick_.bake(roboto_regular, 24.0F);
    ok = big_.bake(roboto_medium, 50.0F) && ok;
    ok = unit_.bake(roboto_regular, 22.0F) && ok;
    ok = unit2_.bake(roboto_regular, 18.0F) && ok;
    ok = end_.bake(roboto_medium, 20.0F) && ok;
    ok = cap_.bake(roboto_regular, 19.0F) && ok;
    ok = info_.bake(roboto_medium, 30.0F) && ok;
    ok = sub_.bake(roboto_regular, 18.0F) && ok;
    ok = msg_.bake(roboto_medium, 34.0F) && ok;
    ok = gear_.bake(roboto_medium, 40.0F) && ok;
    ok = icon_.bake(roboto_medium, 18.0F) && ok;
    ok = foot_.bake(roboto_regular, 12.0F) && ok;
    return ok;
}

/* One round gauge: scale ring, blue haze on the face, ticks and numbers every `step`, inner ring, optional red zone. */
void ClusterScene::drawGauge(const Canvas& f, int cx, int cy, int vmax, int step, int redFrom, int labelDiv) const
{
    for (int i = 0; i < 12; ++i) {   // face haze
        f.ring(cx, cy, static_cast<float>(kRadius - 70 - (i * 3)), static_cast<float>(kRadius - 56 - (i * 3) + 14), static_cast<float>(kSweepStart + 20.0), static_cast<float>(kSweepStart + kSweep - 20.0), kBlue, 0.035F);
    }
    f.ring(cx, cy, static_cast<float>(kRadius + 6), static_cast<float>(kRadius + 9), static_cast<float>(kSweepStart - 3.0), static_cast<float>(kSweepStart + kSweep + 3.0), kWhite, 0.9F);    // outer arc
    f.ring(cx, cy, static_cast<float>(kRadius - 14), static_cast<float>(kRadius - 12), static_cast<float>(kSweepStart - 3.0), static_cast<float>(kSweepStart + kSweep + 3.0), kBlue, 0.45F);   // inner thin arc
    f.ring(cx, cy, 90.0F, 92.0F, 0.0F, 360.0F, kDim, 1.0F);                                                                                                                            // ring round the readout
    if (redFrom > 0) {
        const double a0 = (kSweepStart + ((kSweep * static_cast<double>(redFrom)) / static_cast<double>(vmax)));
        for (int i = 0; i < 4; ++i) {   // red zone haze
            f.ring(cx, cy, static_cast<float>(kRadius - 40 + (i * 6)), static_cast<float>(kRadius - 14), static_cast<float>(a0), static_cast<float>(kSweepStart + kSweep + 3.0), kRed, 0.05F + (0.04F * static_cast<float>(i)));
        }
        f.ring(cx, cy, static_cast<float>(kRadius - 14), static_cast<float>(kRadius + 5), static_cast<float>(a0), static_cast<float>(kSweepStart + kSweep + 3.0), kRed, 0.95F);
    }
    for (int v = 0; v <= vmax; v += step / 2) {
        const double a = kSweepStart + ((kSweep * static_cast<double>(v)) / static_cast<double>(vmax));
        const bool major = (v % step) == 0;
        const Point p0 = polar(cx, cy, static_cast<double>(kRadius - (major ? 34 : 24)), a);
        const Point p1 = polar(cx, cy, static_cast<double>(kRadius - 12), a);
        f.line(p0.x, p0.y, p1.x, p1.y, major ? 4.0F : 2.2F, ((redFrom > 0) && (v >= redFrom)) ? kRed : kWhite, 1.0F);
        if (major) {
            const Point l = polar(cx, cy, static_cast<double>(kRadius - 56), a);
            sdv::ui::TextBuffer<16> label;
            label.appendInt(v / labelDiv);
            tick_.drawCentered(f, l.x, l.y, kWhite, label.c_str());
        }
    }
}

/* A bar with end letters, drawn once; the fill is dynamic. */
void ClusterScene::drawBarBackground(const Canvas& f, int cx, int y, const char* left, const char* right) const
{
    f.frame((cx - (kBarW / 2)) - 2, y - 2, kBarW + 4, kBarH + 4, 2, kDim);
    for (int i = 1; i < 4; ++i) {
        f.rect((cx - (kBarW / 2)) + ((i * kBarW) / 4), y - 2, 1, kBarH + 4, kDim);
    }
    end_.drawCentered(f, static_cast<float>(((cx - (kBarW / 2)) - 14)), static_cast<float>(y) + (static_cast<float>(kBarH) / 2.0F), kWhite, left);
    end_.drawCentered(f, static_cast<float>(cx + (kBarW / 2) + 22), static_cast<float>(y) + (static_cast<float>(kBarH) / 2.0F), kWhite, right);
}

void ClusterScene::drawIcons(const Canvas& f, const ClusterState* s, bool litOnly) const
{
    if (!litOnly) {
        iconLowBeam(f, kLowBeamX, kBeamY, kFaint);
        iconHighBeam(f, kHighBeamX, kBeamY, kFaint);
    } else {
        if ((s != nullptr) && s->lowBeamOn) {
            iconLowBeam(f, kLowBeamX, kBeamY, kGreen);
        }
        if ((s != nullptr) && s->highBeamOn) {
            iconHighBeam(f, kHighBeamX, kBeamY, kHighBeam);
        }
    }
    struct Icon {
        int x{0};
        void (*draw)(const Canvas&, const sdv::ui::Font&, int, int, Colour){nullptr};
        bool on{false};
        Colour colour{0U};
    };
    const std::array<Icon, 6> icons{{{158, iconAbs, (s != nullptr) && s->absOn, kAmber},
                                     {262, iconObstacle, (s != nullptr) && s->obstacleOn, kAmber},
                                     {356, iconFault, (s != nullptr) && s->faultOn, kAmber},
                                     {652, iconBrake, (s != nullptr) && s->brakeOn, kRed},
                                     {740, iconBattery, (s != nullptr) && s->batteryWarn, kRed},
                                     {830, iconLink, (s != nullptr) && s->linkOk, kGreen}}};
    for (const Icon& ic : icons) {
        if (litOnly && !ic.on) {
            continue;
        }
        ic.draw(f, icon_, ic.x, 540, litOnly ? ic.colour : kFaint);
    }
    struct Function {
        int x{0};
        const char* name{""};
        Telltale state{Telltale::Quiet};
        bool blinkLit{true};
    };
    const bool check = (s != nullptr) && s->lampCheck;
    const std::array<Function, 2> functions{{{kEmergencyX, "AEB", (s != nullptr) ? s->emergencyBraking : Telltale::Quiet, (s == nullptr) || s->emergencyLit},
                                             {kStabilityX, "ESC", (s != nullptr) ? s->stability : Telltale::Quiet, (s == nullptr) || s->stabilityLit}}};
    for (const Function& function : functions) {
        if (!litOnly) {
            telltale(f, icon_, function.x, 540, function.name, kFaint, false);
        } else if (function.state == Telltale::Unavailable) {
            telltale(f, icon_, function.x, 540, function.name, kAmber, true);
        } else if (check || ((function.state == Telltale::Acting) && function.blinkLit)) {
            telltale(f, icon_, function.x, 540, function.name, kAmber, false);
        }
    }
}

void ClusterScene::drawBackground(const Canvas& f) const
{
    f.clear(kBlack);
    drawGauge(f, kLeftCx, kCy, 240, 20, 0, 1);
    drawGauge(f, kRightCx, kCy, 80, 10, 65, 10);   // rpm in hundreds: labels 0 to 8, red zone from 6.5
    unit_.drawCentered(f, static_cast<float>(kLeftCx), static_cast<float>(kCy + 38), kWhite, "km/h");
    unit2_.drawCentered(f, static_cast<float>(kRightCx), static_cast<float>(kCy + 35), kWhite, "RPMx1000");
    /* Centre: information area (text only, no panel), road with a vehicle seen from behind, gear selector. The area at x 372 to 652,
     * y 94 to 254 (the grey rectangle of the reference, a marker for where text goes) is plain black. */
    for (int i = 0; i < 6; ++i) {   // glow over the road
        f.ring(512, 480, static_cast<float>(120 - (i * 14)), 190.0F, 240.0F, 300.0F, kBlue, 0.035F);
    }
    const float vx = 512.0F;
    const float vy = 292.0F;   // road edges converge
    f.line(vx - 8.0F, vy, 392.0F, 440.0F, 3.0F, kBlue, 0.7F);
    f.line(vx + 8.0F, vy, 632.0F, 440.0F, 3.0F, kBlue, 0.7F);
    f.line(vx - 3.0F, vy + 6.0F, 468.0F, 440.0F, 2.0F, kDim, 0.8F);
    f.line(vx + 3.0F, vy + 6.0F, 556.0F, 440.0F, 2.0F, kDim, 0.8F);
    f.rect(482, 316, 60, 30, rgb(34U, 40U, 52U));   // the vehicle: body, cabin, lamps
    f.rect(490, 304, 44, 16, rgb(28U, 34U, 46U));
    f.rect(484, 322, 12, 6, kRed);
    f.rect(528, 322, 12, 6, kRed);
    f.rect(486, 346, 10, 6, rgb(10U, 12U, 16U));
    f.rect(528, 346, 10, 6, rgb(10U, 12U, 16U));
    static constexpr std::array<const char*, 4> gears{{"P", "R", "N", "D"}};
    for (std::size_t i = 0; i < gears.size(); ++i) {
        gear_.drawCentered(f, gearX(i), 446.0F, kDim, gears[i]);
    }
    drawBarBackground(f, kLeftCx, 372, "E", "F");
    drawBarBackground(f, kRightCx, 372, "C", "H");
    cap_.drawCentered(f, static_cast<float>(kLeftCx), 353.0F, kLabel, "BATTERY");
    drawIcons(f, nullptr, false);
}

void ClusterScene::draw(const Canvas& f, const ClusterState& s) const
{
    /* Needles. The needle is a short segment lying over the band of numbers and ticks (about 0.55 to 0.9 of the radius), as in the
     * reference: it does not run from the centre and does not touch the readout. A soft glow under a thin bright core. */
    const double fs = sdv::ui::clampValue(s.speedKmh / 240.0, 0.0, 1.0);
    const double fp = sdv::ui::clampValue(s.rpm / 8000.0, 0.0, 1.0);
    needle(f, kLeftCx, kCy, kSweepStart + (kSweep * fs), kNeedleBlue);
    needle(f, kRightCx, kCy, kSweepStart + (kSweep * fp), kWhite);
    /* Numbers. */
    sdv::ui::TextBuffer<64> speed;
    speed.appendInt(static_cast<int>(s.speedKmh + 0.5));
    big_.drawCentered(f, static_cast<float>(kLeftCx), static_cast<float>(kCy), kWhite, speed.c_str());
    sdv::ui::TextBuffer<64> rpm;
    rpm.appendFixed(s.rpm / 1000.0, 1);
    big_.drawCentered(f, static_cast<float>(kRightCx), static_cast<float>(kCy), kWhite, rpm.c_str());
    /* Gear. */
    for (std::size_t i = 0; i < kGears.size(); ++i) {
        if (kGears[i] == s.gear) {
            const std::array<char, 2> one{{kGears[i], '\0'}};
            gear_.drawCentered(f, gearX(i), 446.0F, kOrange, one.data());
        }
    }
    /* Bars and the lines under them. */
    fillBar(f, kLeftCx, 372, s.batteryPct, (s.batteryPct > 20.0) ? kBlue : kAmber);
    /* The right bar: the processor's temperature, 30 C empty to 85 C full (85 C is where the firmware throttles). */
    sdv::ui::TextBuffer<64> temp;
    if (s.socTempC >= 0.0) {
        Colour c = kRed;
        if (s.socTempC < 70.0) {
            c = kBlue;
        } else if (s.socTempC < 80.0) {
            c = kAmber;
        } else {
            // hot: red
        }
        fillBar(f, kRightCx, 372, ((s.socTempC - 30.0) / 55.0) * 100.0, c);
        temp.append("CPU TEMP ").appendInt(static_cast<int>(s.socTempC + 0.5)).append("\260C");
    } else {
        temp.append("CPU TEMP --");
    }
    cap_.drawCentered(f, static_cast<float>(kRightCx), 353.0F, kLabel, temp.c_str());
    sdv::ui::TextBuffer<64> range;
    range.appendInt(static_cast<int>(s.rangeKm + 0.5)).append(" km");
    info_.drawCentered(f, static_cast<float>(kLeftCx), 425.0F, kWhite, range.c_str());
    sub_.drawCentered(f, static_cast<float>(kLeftCx), 449.0F, kLabel, "RANGE");
    sdv::ui::TextBuffer<64> trip;
    trip.appendFixed(s.tripKm, 1).append(" km");
    info_.drawCentered(f, static_cast<float>(kRightCx), 425.0F, kWhite, trip.c_str());
    sub_.drawCentered(f, static_cast<float>(kRightCx), 449.0F, kLabel, "TRIP");
    /* Information area: the message, on one line, or on two where it holds a line break. */
    const Colour messageColour = (s.obstacleOn || s.brakeOn || (s.emergencyBraking != Telltale::Quiet) || (s.stability != Telltale::Quiet)) ? kAmber : kWhite;
    const char* const message = (s.message != nullptr) ? s.message : "";
    const char* const lineBreak = std::strchr(message, '\n');
    if (lineBreak == nullptr) {
        msg_.drawCentered(f, 512.0F, 170.0F, messageColour, message);
    } else {
        std::array<char, 32> first{};
        const std::size_t length = std::min(static_cast<std::size_t>(lineBreak - message), first.size() - 1U);
        std::memcpy(first.data(), message, length);
        msg_.drawCentered(f, 512.0F, 152.0F, messageColour, first.data());
        msg_.drawCentered(f, 512.0F, 192.0F, messageColour, lineBreak + 1);
    }
    const char* const note = (s.cruiseNote != nullptr) ? s.cruiseNote : "";
    if (s.cruiseKmh > 0) {
        sdv::ui::TextBuffer<32> cruise;
        cruise.append("CRUISE ").appendInt(s.cruiseKmh);
        cap_.drawCentered(f, 512.0F, 214.0F, rgb(70U, 210U, 110U), cruise.c_str());
    }
    if (note[0] != '\0') {
        cap_.drawCentered(f, 512.0F, 242.0F, kAmber, note);
    }
    /* Turn signals and warning lights. */
    f.triangle(304.0F, 40.0F, 336.0F, 24.0F, 336.0F, 56.0F, s.turnLeft ? kGreen : kFaint);
    f.triangle(720.0F, 40.0F, 688.0F, 24.0F, 688.0F, 56.0F, s.turnRight ? kGreen : kFaint);
    drawIcons(f, &s, true);
    sdv::ui::TextBuffer<64> footer;
    footer.append(s.liveData ? "FRAME " : "RANDOM DATA   FRAME ").appendUnsigned(s.frame);
    foot_.drawCentered(f, 512.0F, 587.0F, kFaint, footer.c_str());
}

}  // namespace sdv::cluster
