/* See attitude.hpp. */
#include "attitude.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

#include "layout.hpp"
#include "../common/text.hpp"

namespace sdv::ui {

namespace {

constexpr double kPixelsPerDegree = 6.0;   // of pitch in the horizon
constexpr double kAccelRange = 0.6;        // acceleration at the edge of the acceleration dial, in g

constexpr int kBoxX = 150;                 // aircraft mode: the horizon box ...
constexpr int kBoxY = 90;
constexpr int kBoxW = 640;
constexpr int kBoxH = 560;
constexpr int kReadX = 830;                // ... and the readouts beside it

constexpr int kToggleX = 1000;             // the mode switch, top right of the main area
constexpr int kToggleY = 20;
constexpr int kToggleW = 250;
constexpr int kToggleH = 52;

constexpr int kDialRadius = 118;           // raw mode: four dials in a row
constexpr int kDialCy = 330;
constexpr std::array<int, 4> kDialCx{{287, 562, 837, 1112}};

/* 0 = normal, 1 = close to the limit (yellow), 2 = at or past it (red). */
int warnLevel(double degrees) noexcept
{
    const double a = std::fabs(degrees);
    int level = 0;
    if (a >= AttitudeApp::kRangeDegrees) {
        level = 2;
    } else if (a >= AttitudeApp::kWarnDegrees) {
        level = 1;
    } else {
        // normal
    }
    return level;
}

int worstLevel(const AttitudeData& a) noexcept { return std::max(warnLevel(a.pitch), warnLevel(a.roll)); }

Colour levelColour(int level) noexcept
{
    Colour c = kText;
    if (level == 2) {
        c = kWarningRed;
    } else if (level == 1) {
        c = kYellow;
    } else {
        // normal
    }
    return c;
}

Colour markColour(int degrees) noexcept
{
    const int a = std::abs(degrees);
    Colour c = kText;
    if (a >= 45) {
        c = kWarningRed;
    } else if (a >= 30) {
        c = kYellow;
    } else {
        // normal
    }
    return c;
}

Colour mix(Colour a, Colour b, double t) noexcept   // t = 0: a, t = 1: b
{
    const auto channel = [&](unsigned shift) {
        const double ca = static_cast<double>((a >> shift) & 255U);
        const double cb = static_cast<double>((b >> shift) & 255U);
        return static_cast<std::uint32_t>(static_cast<int>((ca * (1.0 - t)) + (cb * t)));
    };
    return rgb(channel(16U), channel(8U), channel(0U));
}

struct Point {
    float x;
    float y;
};

/* (dx, dy) from (cx, cy), turned clockwise by `deg` on the screen. */
Point rotate(double cx, double cy, double dx, double dy, double deg) noexcept
{
    const double r = (deg * kPi) / 180.0;
    const double c = std::cos(r);
    const double s = std::sin(r);
    return Point{static_cast<float>(cx + ((dx * c) - (dy * s))), static_cast<float>(cy + ((dx * s) + (dy * c)))};
}

void lineRotated(const Canvas& canvas, double cx, double cy, double dx0, double dy0, double dx1, double dy1, double deg, double w, Colour c) noexcept
{
    const Point a = rotate(cx, cy, dx0, dy0, deg);
    const Point b = rotate(cx, cy, dx1, dy1, deg);
    canvas.line(a.x, a.y, b.x, b.y, static_cast<float>(w), c);
}

/* A value in degrees as text with one or no decimals and the degree sign (Latin-1). */
TextBuffer<40> degreesText(double v, int decimals, bool plus)
{
    TextBuffer<40> t;
    t.appendFixed(v, decimals, plus).append("\260");
    return t;
}

const char* limitWord(int level) noexcept { return (level == 2) ? "TILT LIMIT" : "TILT"; }

void readout(const Canvas& canvas, const Fonts& fonts, int y, const char* label, const char* value, Colour c)
{
    static_cast<void>(fonts.sub.draw(canvas, static_cast<float>(kReadX), static_cast<float>(y), kDim, label));
    static_cast<void>(fonts.num.draw(canvas, static_cast<float>(kReadX), static_cast<float>(y + 52), c, value));
}

/* The scale of the pitch and roll dials: 270 degrees, zero at the top. */
void dialArc(const Canvas& g, const Fonts& fonts, int cx, int cy)
{
    g.ring(cx, cy, 98.0F, 106.0F, 180.0F, 360.0F, rgb(60U, 78U, 118U));                        // -30 to +30
    g.ring(cx, cy, 98.0F, 106.0F, 135.0F, 180.0F, kYellow);
    g.ring(cx, cy, 98.0F, 106.0F, 360.0F, 405.0F, kYellow);
    for (int v = -45; v <= 45; v += 15) {
        const double ang = 135.0 + (3.0 * static_cast<double>(v + 45));
        const Colour col = markColour(v);
        const double ca = std::cos((ang * kPi) / 180.0);
        const double sa = std::sin((ang * kPi) / 180.0);
        g.line(static_cast<float>(cx + (92.0 * ca)), static_cast<float>(cy + (92.0 * sa)), static_cast<float>(cx + (112.0 * ca)), static_cast<float>(cy + (112.0 * sa)), 3.0F, col);
        TextBuffer<8> t;
        t.appendInt(std::abs(v));
        fonts.note.drawCentered(g, static_cast<float>(cx + (76.0 * ca)), static_cast<float>(cy + (76.0 * sa)), col, t.c_str());
    }
}

/* What the screen says about where its values come from. */
const char* sourceNote(AttitudeSource source) noexcept
{
    switch (source) {
        case AttitudeSource::Vehicle:
            return "vehicle data, copied by QNX; no heading";
        case AttitudeSource::NoData:
            return "NO VEHICLE DATA";
        case AttitudeSource::Simulated:
            break;
    }
    return "simulated data: no sensor is connected";
}

/* A small vehicle outline, side view or rear view, turned by `deg`. */
void car(const Canvas& canvas, double cx, double cy, double deg, bool sideView, Colour c)
{
    using Quad = std::array<std::array<double, 2>, 4>;
    static constexpr Quad sideBody{{{{-46, -4}}, {{46, -4}}, {{46, 12}}, {{-46, 12}}}};
    static constexpr Quad sideCab{{{{-22, -4}}, {{-12, -20}}, {{24, -20}}, {{32, -4}}}};
    static constexpr Quad rearBody{{{{-34, -10}}, {{34, -10}}, {{34, 12}}, {{-34, 12}}}};
    static constexpr Quad rearCab{{{{-24, -10}}, {{-17, -26}}, {{17, -26}}, {{24, -10}}}};
    const Quad& body = sideView ? sideBody : rearBody;
    const Quad& cab = sideView ? sideCab : rearCab;
    for (std::size_t i = 0; i < 4U; ++i) {
        const std::size_t j = (i + 1U) % 4U;
        lineRotated(canvas, cx, cy, body[i][0], body[i][1], body[j][0], body[j][1], deg, 3.0, c);
        if (i < 3U) {
            lineRotated(canvas, cx, cy, cab[i][0], cab[i][1], cab[i + 1U][0], cab[i + 1U][1], deg, 3.0, c);
        }
    }
    const std::array<double, 2> wheels{{sideView ? -28.0 : -34.0, sideView ? 28.0 : 34.0}};
    for (const double wx : wheels) {
        const Point p = rotate(cx, cy, wx, 14.0, deg);
        canvas.disc(p.x, p.y, 9.0F, c);
    }
}

/* On the 270 degree scale of the pitch and roll dials. */
void needle(const Canvas& canvas, int cx, int cy, double value, Colour c)
{
    const double ang = ((135.0 + (3.0 * (clampValue(value, -AttitudeApp::kRangeDegrees, AttitudeApp::kRangeDegrees) + 45.0))) * kPi) / 180.0;
    canvas.line(static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cx + (100.0 * std::cos(ang))), static_cast<float>(cy + (100.0 * std::sin(ang))), 5.0F, c);
    canvas.disc(static_cast<float>(cx), static_cast<float>(cy), 8.0F, c);
}

}  // namespace

AttitudeData AttitudeApp::simulate(double t) noexcept
{
    const double ar = 20.0 + (28.0 * (0.5 + (0.5 * std::sin(0.05 * t))));
    const double ap = 10.0 + (32.0 * (0.5 + (0.5 * std::sin((0.043 * t) + 1.0))));
    AttitudeData a;
    a.roll = ar * std::sin(0.31 * t);
    a.pitch = ap * std::sin((0.23 * t) + 0.6);
    a.heading = std::fmod(t * 6.0, 360.0);
    a.lateral = 0.45 * std::sin(0.9 * t) * std::sin(0.2 * t);
    a.longitudinal = 0.35 * std::sin((0.6 * t) + 1.0);
    return a;
}

bool AttitudeApp::touchDown(int x, int y)
{
    if (inside(x, y, kToggleX, kToggleY, kToggleW, kToggleH)) {
        // the left half selects aircraft mode, the right half raw mode
        mode_ = (x >= (kToggleX + (kToggleW / 2))) ? AttitudeMode::Raw : AttitudeMode::Aircraft;
    }
    return false;
}

void AttitudeApp::touchMove(int /*x*/, int /*y*/) {}

void AttitudeApp::touchUp() {}

void AttitudeApp::tick(double now, double /*dt*/)
{
    if (!fed_) {
        data_ = simulate(now);   // no host gives the vehicle's data (the laptop's renders)
    }
}

void AttitudeApp::prepare(const Fonts& fonts)
{
    if (rawBackground_.empty()) {
        rawBackground_.assign(static_cast<std::size_t>(kWidth) * static_cast<std::size_t>(kHeight), 0U);
        drawRawBackground(Canvas(rawBackground_.data(), kWidth, kHeight, kWidth), fonts);
    }
}

void AttitudeApp::draw(const Canvas& canvas, const Fonts& fonts, double /*time*/) const
{
    static_cast<void>(fonts.title.draw(canvas, static_cast<float>(kAreaX + 30), 56.0F, kText, "Attitude"));
    canvas.rect(kToggleX, kToggleY, kToggleW, kToggleH, kPanelDark);
    canvas.frame(kToggleX, kToggleY, kToggleW, kToggleH, 2, kPanel);
    const int selectedX = (mode_ == AttitudeMode::Raw) ? (kToggleX + (kToggleW / 2)) : kToggleX;
    canvas.rect(selectedX, kToggleY, kToggleW / 2, kToggleH, kSelected);
    fonts.label.drawCentered(canvas, static_cast<float>(kToggleX + (kToggleW / 4)), static_cast<float>(kToggleY + (kToggleH / 2)), kText, "Aircraft");
    fonts.label.drawCentered(canvas, static_cast<float>(kToggleX + ((3 * kToggleW) / 4)), static_cast<float>(kToggleY + (kToggleH / 2)), kText, "Raw");
    if (mode_ == AttitudeMode::Raw) {
        drawRaw(canvas, fonts);
    } else {
        drawHorizon(canvas, fonts);
        drawReadouts(canvas, fonts);
    }
}

void AttitudeApp::drawHorizon(const Canvas& canvas, const Fonts& fonts) const
{
    const Canvas b = canvas.window(kBoxX, kBoxY, kBoxW, kBoxH);   // a window on the box: drawing outside it is cut off
    const AttitudeData& a = data_;
    const int warn = worstLevel(a);
    const double pc = clampValue(a.pitch, -kRangeDegrees, kRangeDegrees);
    const double rc = clampValue(a.roll, -kRangeDegrees, kRangeDegrees);
    const Colour sky = rgb(46U, 112U, 200U);
    Colour gnd = rgb(122U, 84U, 45U);
    if (warn == 2) {
        gnd = rgb(190U, 38U, 38U);
    } else if (warn == 1) {
        gnd = rgb(205U, 158U, 18U);
    } else {
        // normal: brown
    }
    const double phi = (rc * kPi) / 180.0;
    const double c = std::cos(phi);
    const double sn = std::sin(phi);
    const double pitchPx = pc * kPixelsPerDegree;
    const double cx = static_cast<double>(kBoxW) / 2.0;
    const double cy = static_cast<double>(kBoxH) / 2.0;
    /* The horizon: a point is sky where v = dy*cos + dx*sin is less than P (dx, dy from the centre); one row at a time, the edge smoothed over one pixel. */
    for (int y = 0; y < kBoxH; ++y) {
        std::uint32_t* const row = b.row(y);
        const double base = (((static_cast<double>(y) + 0.5) - cy) * c) - pitchPx;
        if (std::fabs(sn) < 1e-4) {
            const Colour col = mix(sky, gnd, clampValue(base + 0.5, 0.0, 1.0));
            std::fill(row, row + kBoxW, col);
            continue;
        }
        const double xt = ((-base / sn) + cx) - 0.5;
        const double hw = 0.5 / std::fabs(sn);
        const int xa = static_cast<int>(clampValue(std::floor(xt - hw), 0.0, static_cast<double>(kBoxW)));
        const int xb = static_cast<int>(clampValue(std::ceil(xt + hw), 0.0, static_cast<double>(kBoxW)));
        const Colour left = (sn > 0.0) ? sky : gnd;
        const Colour right = (sn > 0.0) ? gnd : sky;
        std::fill(row, row + xa, left);
        for (int x = xa; x < xb; ++x) {
            row[x] = mix(sky, gnd, clampValue((base + (((static_cast<double>(x) + 0.5) - cx) * sn)) + 0.5, 0.0, 1.0));
        }
        std::fill(row + xb, row + kBoxW, right);
    }
    /* The pitch ladder, turned with the horizon; the marks near the limit are yellow and red. */
    const double vh = pitchPx;   // the horizon's offset along the vertical axis
    {
        const double dx0 = (-900.0 * c) + (vh * sn);
        const double dy0 = (vh * c) + (900.0 * sn);
        const double dx1 = (900.0 * c) + (vh * sn);
        const double dy1 = (vh * c) - (900.0 * sn);
        b.line(static_cast<float>(cx + dx0), static_cast<float>(cy + dy0), static_cast<float>(cx + dx1), static_cast<float>(cy + dy1), 3.0F, kText);
    }
    for (int p = -45; p <= 45; p += 5) {
        if (p == 0) {
            continue;
        }
        const double vm = (pc - static_cast<double>(p)) * kPixelsPerDegree;
        const double len = ((p % 10) == 0) ? 70.0 : 35.0;
        const Colour col = markColour(p);
        const float x0 = static_cast<float>((cx - (len * c)) + (vm * sn));
        const float y0 = static_cast<float>((cy + (vm * c)) + (len * sn));
        const float x1 = static_cast<float>((cx + (len * c)) + (vm * sn));
        const float y1 = static_cast<float>((cy + (vm * c)) - (len * sn));
        b.line(x0, y0, x1, y1, 3.0F, col);
        if ((p % 10) == 0) {
            TextBuffer<8> t;
            t.appendInt(std::abs(p));
            fonts.note.drawCentered(b, static_cast<float>(static_cast<double>(x0) - (24.0 * c)), static_cast<float>(static_cast<double>(y0) - (24.0 * sn)), col, t.c_str());
            fonts.note.drawCentered(b, static_cast<float>(static_cast<double>(x1) + (24.0 * c)), static_cast<float>(static_cast<double>(y1) + (24.0 * sn)), col, t.c_str());
        }
    }
    /* The roll scale on top, fixed, with a pointer that follows the roll. */
    for (int d = -45; d <= 45; d += 5) {
        const double len = ((d % 10) == 0) ? 16.0 : 9.0;
        lineRotated(b, cx, cy, 0.0, -250.0, 0.0, -250.0 - len, static_cast<double>(d), (std::abs(d) >= 30) ? 4.0 : 3.0, markColour(d));
    }
    {
        const Point tip = rotate(cx, cy, 0.0, -246.0, rc);
        const Point l = rotate(cx, cy, -11.0, -224.0, rc);
        const Point r = rotate(cx, cy, 11.0, -224.0, rc);
        b.triangle(tip.x, tip.y, l.x, l.y, r.x, r.y, kAccent);
    }
    /* The vehicle symbol, fixed in the middle. */
    const float fx = static_cast<float>(cx);
    const float fy = static_cast<float>(cy);
    b.line(fx - 115.0F, fy, fx - 42.0F, fy, 6.0F, kAccent);
    b.line(fx - 42.0F, fy, fx - 42.0F, fy + 14.0F, 6.0F, kAccent);
    b.line(fx + 115.0F, fy, fx + 42.0F, fy, 6.0F, kAccent);
    b.line(fx + 42.0F, fy, fx + 42.0F, fy + 14.0F, 6.0F, kAccent);
    b.disc(fx, fy, 6.0F, kAccent);
    /* The slip ball: sideways acceleration. */
    const float ballY = static_cast<float>(kBoxH - 44 - 34);
    b.line(fx - 92.0F, ballY, fx + 92.0F, ballY, 24.0F, rgb(10U, 13U, 22U));
    b.line(fx - 16.0F, ballY - 12.0F, fx - 16.0F, ballY + 12.0F, 2.0F, kDim);
    b.line(fx + 16.0F, ballY - 12.0F, fx + 16.0F, ballY + 12.0F, 2.0F, kDim);
    b.disc(static_cast<float>(cx + (clampValue(a.lateral / 0.5, -1.0, 1.0) * 76.0)), ballY, 10.0F, kText);
    /* The heading tape along the bottom: 8 pixels per degree, ticks every 5. */
    b.rect(0, kBoxH - 44, kBoxW, 44, rgb(10U, 13U, 22U));
    if (a.source == AttitudeSource::Simulated) {   // the vehicle's data holds no heading: an empty band
        for (int d = static_cast<int>(std::floor(a.heading - 42.0)); d <= static_cast<int>(std::ceil(a.heading + 42.0)); ++d) {
            if ((d % 5) != 0) {
                continue;
            }
            const int x = static_cast<int>(cx + ((static_cast<double>(d) - a.heading) * 8.0));
            const int dd = ((d % 360) + 360) % 360;
            const bool major = (dd % 10) == 0;
            b.rect(x - 1, kBoxH - 44, 2, major ? 14 : 8, kText);
            if (major) {
                TextBuffer<8> t;
                const char* card = nullptr;
                if (dd == 0) {
                    card = "N";
                } else if (dd == 90) {
                    card = "E";
                } else if (dd == 180) {
                    card = "S";
                } else if (dd == 270) {
                    card = "W";
                } else {
                    // not a cardinal point: the number
                }
                if (card != nullptr) {
                    t.append(card);
                } else {
                    t.appendInt(dd / 10, 2);
                }
                fonts.sub.drawCentered(b, static_cast<float>(x), static_cast<float>(kBoxH - 14), (card != nullptr) ? kAccent : kText, t.c_str());
            }
        }
        b.triangle(fx, static_cast<float>(kBoxH - 44), fx - 9.0F, static_cast<float>(kBoxH - 44 + 14), fx + 9.0F, static_cast<float>(kBoxH - 44 + 14), kAccent);
    }
    const Colour frameColour = (levelColour(warn) == kText) ? kDim : levelColour(warn);
    canvas.frame(kBoxX - 2, kBoxY - 2, kBoxW + 4, kBoxH + 4, 2, frameColour);
}

void AttitudeApp::drawReadouts(const Canvas& canvas, const Fonts& fonts) const
{
    const AttitudeData& a = data_;
    const bool known = a.source != AttitudeSource::NoData;   // without data no value is shown, not even a zero
    readout(canvas, fonts, 110, "Pitch", known ? degreesText(a.pitch, 1, true).c_str() : "--", levelColour(warnLevel(a.pitch)));
    readout(canvas, fonts, 220, "Roll", known ? degreesText(a.roll, 1, true).c_str() : "--", levelColour(warnLevel(a.roll)));
    readout(canvas, fonts, 330, "Heading", (a.source == AttitudeSource::Simulated) ? degreesText(a.heading, 0, false).c_str() : "--", kText);
    TextBuffer<40> b;
    if (known) {
        b.appendFixed(a.lateral, 2, true).append(" g");
    } else {
        b.append("--");
    }
    static_cast<void>(fonts.sub.draw(canvas, static_cast<float>(kReadX), 450.0F, kDim, "Sideways"));
    static_cast<void>(fonts.item.draw(canvas, static_cast<float>(kReadX + 150), 450.0F, kText, b.c_str()));
    TextBuffer<40> c;
    if (known) {
        c.appendFixed(a.longitudinal, 2, true).append(" g");
    } else {
        c.append("--");
    }
    static_cast<void>(fonts.sub.draw(canvas, static_cast<float>(kReadX), 490.0F, kDim, "Forward"));
    static_cast<void>(fonts.item.draw(canvas, static_cast<float>(kReadX + 150), 490.0F, kText, c.c_str()));
    const int w = worstLevel(a);
    if (w != 0) {
        static_cast<void>(fonts.item.draw(canvas, static_cast<float>(kReadX), 560.0F, levelColour(w), limitWord(w)));
    }
    static_cast<void>(fonts.note.draw(canvas, static_cast<float>(kReadX), 640.0F, (a.source == AttitudeSource::NoData) ? levelColour(1) : kDim, sourceNote(a.source)));
}

void AttitudeApp::drawRawBackground(const Canvas& g, const Fonts& fonts)
{
    g.clear(kBackground);
    static constexpr std::array<const char*, 4> titles{{"Heading", "Pitch", "Roll", "Acceleration, from above"}};
    for (std::size_t i = 0; i < 4U; ++i) {
        const int cx = kDialCx[i];
        const int cy = kDialCy;
        g.disc(static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(kDialRadius), kPanelDark);
        g.ring(cx, cy, static_cast<float>(kDialRadius - 2), static_cast<float>(kDialRadius + 1), 0.0F, 360.0F, kPanel);
        fonts.sub.drawCentered(g, static_cast<float>(cx), static_cast<float>(cy + kDialRadius + 78), kDim, titles[i]);
    }
    int cx = kDialCx[0];
    const int cy = kDialCy;                              // the compass: ticks every 10 degrees, the letters
    for (int d = 0; d < 360; d += 10) {
        const double ca = std::sin((static_cast<double>(d) * kPi) / 180.0);
        const double sa = -std::cos((static_cast<double>(d) * kPi) / 180.0);
        const bool major = (d % 30) == 0;
        const double inner = major ? 94.0 : 100.0;
        g.line(static_cast<float>(cx + (inner * ca)), static_cast<float>(cy + (inner * sa)), static_cast<float>(cx + (110.0 * ca)), static_cast<float>(cy + (110.0 * sa)), major ? 3.0F : 2.0F, kText);
    }
    fonts.label.drawCentered(g, static_cast<float>(cx), static_cast<float>(cy - 74), kAccent, "N");
    fonts.label.drawCentered(g, static_cast<float>(cx + 74), static_cast<float>(cy), kText, "E");
    fonts.label.drawCentered(g, static_cast<float>(cx), static_cast<float>(cy + 74), kText, "S");
    fonts.label.drawCentered(g, static_cast<float>(cx - 74), static_cast<float>(cy), kText, "W");
    dialArc(g, fonts, kDialCx[1], kDialCy);
    dialArc(g, fonts, kDialCx[2], kDialCy);
    cx = kDialCx[3];                                     // acceleration from above: rings at 0.2, 0.4 and 0.6 g, a cross
    for (int k = 1; k <= 3; ++k) {
        const float radius = static_cast<float>(k * 100) / 3.0F;
        g.ring(cx, cy, radius - 1.0F, radius + 1.0F, 0.0F, 360.0F, (k == 3) ? kDim : kPanel);
    }
    g.line(static_cast<float>(cx - 108), static_cast<float>(cy), static_cast<float>(cx + 108), static_cast<float>(cy), 2.0F, kPanel);
    g.line(static_cast<float>(cx), static_cast<float>(cy - 108), static_cast<float>(cx), static_cast<float>(cy + 108), 2.0F, kPanel);
    fonts.note.drawCentered(g, static_cast<float>(cx), static_cast<float>(cy - 84), kDim, "forward");
}

void AttitudeApp::drawRaw(const Canvas& canvas, const Fonts& fonts) const
{
    const AttitudeData& a = data_;
    for (int y = 120; y < 600; ++y) {                    // the static dials
        const std::uint32_t* const src = rawBackground_.data() + ((static_cast<std::size_t>(y) * static_cast<std::size_t>(kWidth)) + 150U);
        std::copy(src, src + 1100, canvas.row(y) + 150);
    }
    const int cy = kDialCy;
    const int vy = cy + kDialRadius + 44;
    const double hd = (a.heading * kPi) / 180.0;         // heading
    int cx = kDialCx[0];
    const bool haveHeading = a.source == AttitudeSource::Simulated;
    if (haveHeading) {
        canvas.line(static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cx + (96.0 * std::sin(hd))), static_cast<float>(cy - (96.0 * std::cos(hd))), 5.0F, kAccent);
    }
    canvas.disc(static_cast<float>(cx), static_cast<float>(cy), 8.0F, kAccent);
    fonts.num.drawCentered(canvas, static_cast<float>(cx), static_cast<float>(vy), kText, haveHeading ? degreesText(a.heading, 0, false).c_str() : "--");
    const Colour pc = levelColour(warnLevel(a.pitch));   // pitch and roll
    const Colour rc = levelColour(warnLevel(a.roll));
    car(canvas, kDialCx[1], cy + 6, -clampValue(a.pitch, -kRangeDegrees, kRangeDegrees), true, pc);
    needle(canvas, kDialCx[1], cy, a.pitch, pc);
    const bool known = a.source != AttitudeSource::NoData;
    fonts.num.drawCentered(canvas, static_cast<float>(kDialCx[1]), static_cast<float>(vy), pc, known ? degreesText(a.pitch, 1, true).c_str() : "--");
    car(canvas, kDialCx[2], cy + 6, clampValue(a.roll, -kRangeDegrees, kRangeDegrees), false, rc);
    needle(canvas, kDialCx[2], cy, a.roll, rc);
    fonts.num.drawCentered(canvas, static_cast<float>(kDialCx[2]), static_cast<float>(vy), rc, known ? degreesText(a.roll, 1, true).c_str() : "--");
    cx = kDialCx[3];                                     // acceleration: the dot moves the way the vehicle accelerates
    double dx = (a.lateral / kAccelRange) * 100.0;
    double dy = (-a.longitudinal / kAccelRange) * 100.0;
    const double r = std::hypot(dx, dy);
    if (r > 100.0) {
        dx *= 100.0 / r;
        dy *= 100.0 / r;
    }
    canvas.line(static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cx + dx), static_cast<float>(cy + dy), 3.0F, kDim);
    canvas.disc(static_cast<float>(cx + dx), static_cast<float>(cy + dy), 11.0F, kAccent);
    TextBuffer<40> g;
    if (known) {
        g.appendFixed(std::hypot(a.lateral, a.longitudinal), 2).append(" g");
    } else {
        g.append("--");
    }
    fonts.num.drawCentered(canvas, static_cast<float>(cx), static_cast<float>(vy), kText, g.c_str());
    const int w = worstLevel(a);
    if (w != 0) {
        static_cast<void>(fonts.item.draw(canvas, 1000.0F, 620.0F, levelColour(w), limitWord(w)));
    }
    static_cast<void>(fonts.note.draw(canvas, 150.0F, 660.0F, (a.source == AttitudeSource::NoData) ? levelColour(1) : kDim, sourceNote(a.source)));
}

}  // namespace sdv::ui
