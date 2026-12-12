/* See infotainment.hpp. */
#include "infotainment.hpp"

#include <cmath>

#include "../common/text.hpp"

namespace sdv::ui {

namespace {

constexpr int kSlotInset = 14;   // the application bar's buttons
constexpr double kBlinkHalfS = 0.4;   // the hazard button's flash, on and off: the truck's (esp32/vehicle/src/outputs.cpp) and the cluster's half period

/* The colour of the knob's ring: green when low, yellow in the middle, red towards the maximum. */
Colour levelColour(double v) noexcept
{
    constexpr double r0 = 60.0;
    constexpr double g0 = 200.0;
    constexpr double b0 = 90.0;
    constexpr double r1 = 255.0;
    constexpr double g1 = 196.0;
    constexpr double b1 = 0.0;
    constexpr double r2 = 230.0;
    constexpr double g2 = 50.0;
    constexpr double b2 = 40.0;
    const auto make = [](double r, double g, double b) {
        return rgb(static_cast<std::uint32_t>(static_cast<int>(r)), static_cast<std::uint32_t>(static_cast<int>(g)), static_cast<std::uint32_t>(static_cast<int>(b)));
    };
    if (v < 0.6) {
        const double k = v / 0.6;
        return make(r0 + ((r1 - r0) * k), g0 + ((g1 - g0) * k), b0 + ((b1 - b0) * k));
    }
    const double k = (v - 0.6) / 0.4;
    return make(r1 + ((r2 - r1) * k), g1 + ((g2 - g1) * k), b1 + ((b2 - b1) * k));
}

void outline(const Canvas& f, float x0, float y0, float x1, float y1, float w, Colour c)
{
    f.line(x0, y0, x1, y0, w, c);
    f.line(x1, y0, x1, y1, w, c);
    f.line(x1, y1, x0, y1, w, c);
    f.line(x0, y1, x0, y0, w, c);
}

/* The pictograms of the column (white outlines). */
void iconHome(const Canvas& f, int cx, int cy, Colour c)
{
    const float x = static_cast<float>(cx);
    const float y = static_cast<float>(cy);
    f.line(x - 26.0F, y - 2.0F, x, y - 26.0F, 3.0F, c);
    f.line(x, y - 26.0F, x + 26.0F, y - 2.0F, 3.0F, c);
    f.line(x - 18.0F, y - 8.0F, x - 18.0F, y + 22.0F, 3.0F, c);
    f.line(x + 18.0F, y - 8.0F, x + 18.0F, y + 22.0F, 3.0F, c);
    f.line(x - 18.0F, y + 22.0F, x + 18.0F, y + 22.0F, 3.0F, c);
    f.line(x - 6.0F, y + 22.0F, x - 6.0F, y + 8.0F, 3.0F, c);
    f.line(x + 6.0F, y + 22.0F, x + 6.0F, y + 8.0F, 3.0F, c);
    f.line(x - 6.0F, y + 8.0F, x + 6.0F, y + 8.0F, 3.0F, c);
}

void iconBack(const Canvas& f, int cx, int cy, Colour c)
{
    const float x = static_cast<float>(cx);
    const float y = static_cast<float>(cy);
    f.line(x + 22.0F, y, x - 22.0F, y, 3.0F, c);
    f.line(x - 22.0F, y, x - 4.0F, y - 18.0F, 3.0F, c);
    f.line(x - 22.0F, y, x - 4.0F, y + 18.0F, 3.0F, c);
}

void iconApps(const Canvas& f, int cx, int cy, Colour c)
{
    const float x = static_cast<float>(cx);
    const float y = static_cast<float>(cy);
    outline(f, x - 24.0F, y - 12.0F, x + 6.0F, y + 18.0F, 3.0F, c);
    outline(f, x - 6.0F, y - 22.0F, x + 24.0F, y + 8.0F, 3.0F, c);
}

void iconHazard(const Canvas& f, int cx, int cy, Colour c)
{
    const float x = static_cast<float>(cx);
    const float y = static_cast<float>(cy);
    for (int k = 0; k < 2; ++k) {
        const float s = (k != 0) ? 0.5F : 1.0F;
        const float yo = (k != 0) ? 5.0F : 0.0F;
        f.line(x, (y - (22.0F * s)) + yo, x - (25.0F * s), y + (16.0F * s) + yo, 3.0F, c);
        f.line(x - (25.0F * s), y + (16.0F * s) + yo, x + (25.0F * s), y + (16.0F * s) + yo, 3.0F, c);
        f.line(x + (25.0F * s), y + (16.0F * s) + yo, x, (y - (22.0F * s)) + yo, 3.0F, c);
    }
}

}  // namespace

bool PlaceholderApp::touchDown(int /*x*/, int /*y*/) { return false; }
void PlaceholderApp::touchMove(int /*x*/, int /*y*/) {}
void PlaceholderApp::touchUp() {}
void PlaceholderApp::tick(double /*now*/, double /*dt*/) {}

void PlaceholderApp::draw(const Canvas& canvas, const Fonts& fonts, double /*time*/) const
{
    static_cast<void>(fonts.title.draw(canvas, static_cast<float>(kAreaX + 30), 56.0F, kText, appName(app_)));
    TextBuffer<80> text;
    text.append(appName(app_)).append(": a placeholder, not built yet");
    fonts.item.drawCentered(canvas, static_cast<float>(kAreaX + (kAreaWidth / 2)), 330.0F, kDim, text.c_str());
}

Infotainment::Infotainment() noexcept
    : navigation_(static_cast<int>(AppId::Navigation)),
      climate_(static_cast<int>(AppId::Climate)),
      phone_(static_cast<int>(AppId::Phone)),
      settings_(static_cast<int>(AppId::Settings)),
#ifdef SDV_LOG_APP
      apps_{{&music_, &attitude_, &navigation_, &climate_, &phone_, &settings_, &rear_, &logs_}}
#else
      apps_{{&music_, &attitude_, &navigation_, &climate_, &phone_, &settings_, &rear_}}
#endif
{
}

bool Infotainment::init()
{
    const bool ok = fonts_.bake();
    attitude_.prepare(fonts_);
    return ok;
}

double Infotainment::knobValue(int x, int y) noexcept
{
    double ang = ((std::atan2(static_cast<double>(y - kKnobCy), static_cast<double>(x - kKnobCx)) * 180.0) / kPi) - kKnobSweepStart;
    while (ang < 0.0) {
        ang += 360.0;
    }
    if (ang > kKnobSweep) {
        ang = (ang > (kKnobSweep + ((360.0 - kKnobSweep) / 2.0))) ? 0.0 : kKnobSweep;   // in the gap at the bottom: the nearer end
    }
    return ang / kKnobSweep;
}

void Infotainment::open(int app) noexcept
{
    open_[static_cast<std::size_t>(app)] = true;
    current_ = app;
    switcher_ = false;
    cruiseShown_ = false;
}

void Infotainment::touch(int x, int y, TouchPhase phase)
{
    touchX_ = x;
    touchY_ = y;
    touchDown_ = (phase != TouchPhase::Up);
    if (phase == TouchPhase::Down) {
        drag_ = Drag::None;
        const auto dist = [&](int cx, int cy) { return std::hypot(static_cast<double>(x - cx), static_cast<double>(y - cy)); };
        if (x < kColumnWidth) {                                                    // the constant column
            if (dist(kKnobCx, kKnobCy) < 62.0) {
                drag_ = Drag::Knob;
                volume_ = knobValue(x, y);
            } else if (dist(60, kHazardCy) < 52.0) {
                hazardOn_ = !hazardOn();   // the opposite of what is shown
                hazardNumber_ = (hazardNumber_ % 0xFFFFU) + 1U;
                hazardWord_ = (hazardNumber_ << 16U) | (hazardOn_ ? 1U : 0U);
                hazardWaiting_ = true;
            } else if (inside(x, y, 0, kColumnIconY[0] - 50, kColumnWidth, 100)) {   // home
                current_ = -1;
                switcher_ = false;
                cruiseShown_ = false;
            } else if (inside(x, y, 0, kColumnIconY[1] - 50, kColumnWidth, 100)) {   // back
                if (switcher_) {
                    switcher_ = false;
                } else {
                    current_ = -1;
                    cruiseShown_ = false;
                }
            } else if (inside(x, y, 0, kColumnIconY[2] - 50, kColumnWidth, 100)) {   // open applications
                switcher_ = !switcher_;
            } else {
                // between the buttons: nothing
            }
        } else if (y >= kBarY) {                                                   // the application bar
            for (int i = 0; i < kAppCount; ++i) {
                if (inside(x, y, slotX(i), kBarY, slotWidth(), kHeight - kBarY)) {
                    open(i);
                }
            }
        } else if (switcher_) {                                                    // a card of the open-applications list, or its close mark
            int k = 0;
            for (int i = 0; i < kAppCount; ++i) {
                if (!open_[static_cast<std::size_t>(i)]) {
                    continue;
                }
                const int cx = cardX(k);
                ++k;
                if (dist(cx + kCardW - 28, kCardY + 28) < 24.0) {
                    open_[static_cast<std::size_t>(i)] = false;
                    apps_[static_cast<std::size_t>(i)]->close();
                    if (current_ == i) {
                        current_ = -1;
                    }
                    break;
                }
                if (inside(x, y, cx, kCardY, kCardW, kCardH)) {
                    current_ = i;
                    switcher_ = false;
                    cruiseShown_ = false;
                    break;
                }
            }
        } else if (current_ >= 0) {                                                // the open application
            if (apps_[static_cast<std::size_t>(current_)]->touchDown(x, y)) {
                drag_ = Drag::App;
            }
        } else if (cruiseShown_) {
            static_cast<void>(cruise_.touchDown(x, y));
        } else if (dist(kCruiseIconX, kCruiseIconY) < static_cast<double>(kCruiseIconR)) {   // the home screen's one button
            cruise_.activate();
            cruiseShown_ = true;
        } else {
            // elsewhere on the home screen: nothing to touch
        }
    } else if (phase == TouchPhase::Move) {
        if (drag_ == Drag::Knob) {
            volume_ = knobValue(x, y);
        } else if ((drag_ == Drag::App) && (current_ >= 0)) {
            apps_[static_cast<std::size_t>(current_)]->touchMove(x, y);
        } else {
            // no drag in progress
        }
    } else if (phase == TouchPhase::Up) {
        if ((drag_ == Drag::App) && (current_ >= 0)) {
            apps_[static_cast<std::size_t>(current_)]->touchUp();
        }
        drag_ = Drag::None;
    } else {
        // a value the touch ring does not define: ignored
    }
}

void Infotainment::tick(double now, double dt)
{
    time_ = now;
    for (Application* app : apps_) {
        app->tick(now, dt);
    }
    cruise_.tick(now, dt);
}

void Infotainment::drawBackground(const Canvas& f) const
{
    f.clear(kBackground);
    f.rect(0, 0, kColumnWidth, kHeight, kColumnColour);
    f.rect(kColumnWidth - 2, 0, 2, kHeight, kPanel);
    iconHome(f, 60, kColumnIconY[0], kText);
    iconBack(f, 60, kColumnIconY[1], kText);
    iconApps(f, 60, kColumnIconY[2], kText);
    f.rect(kAreaX, kBarY, kAreaWidth, kHeight - kBarY, kColumnColour);
    for (int i = 0; i < kAppCount; ++i) {                                          // labelled placeholders for the application icons
        const int x = slotX(i) + kSlotInset;
        const int y = kBarY + kSlotInset;
        const int w = slotWidth() - (2 * kSlotInset);
        const int h = kHeight - kBarY - (2 * kSlotInset);
        f.rect(x, y, w, h, kPanelDark);
        f.frame(x, y, w, h, 2, kPanel);
        fonts_.label.drawCentered(f, static_cast<float>(x + (w / 2)), static_cast<float>(y + (h / 2)), kText, appName(i));
    }
}

void Infotainment::drawColumn(const Canvas& f) const
{
    const double v = volume_;
    const double ang = kKnobSweepStart + (kKnobSweep * v);
    const float kx = static_cast<float>(kKnobCx);
    const float ky = static_cast<float>(kKnobCy);
    f.ring(kKnobCx, kKnobCy, 42.0F, 48.0F, static_cast<float>(kKnobSweepStart), static_cast<float>(kKnobSweepStart + kKnobSweep), kPanel);   // the scale, then the level on it
    if (v > 0.004) {
        f.ring(kKnobCx, kKnobCy, 42.0F, 48.0F, static_cast<float>(kKnobSweepStart), static_cast<float>(ang), levelColour(v));
    }
    f.disc(kx, ky, 36.0F, rgb(78U, 84U, 100U));
    f.disc(kx, ky, 33.0F, rgb(46U, 50U, 62U));
    f.disc(kx, ky, 27.0F, rgb(56U, 61U, 75U));
    const double rad = (ang * kPi) / 180.0;
    f.line(kx + static_cast<float>(10.0 * std::cos(rad)), ky + static_cast<float>(10.0 * std::sin(rad)), kx + static_cast<float>(26.0 * std::cos(rad)), ky + static_cast<float>(26.0 * std::sin(rad)), 4.0F, kText);
    TextBuffer<16> level;
    level.appendInt(static_cast<int>((v * 100.0) + 0.5));
    fonts_.sub.drawCentered(f, kx, ky + 68.0F, kDim, level.c_str());

    if ((current_ < 0) && !switcher_ && !cruiseShown_) {                           // which of the three is active
        f.disc(60.0F, static_cast<float>(kColumnIconY[0]), 46.0F, kText, 0.14F);
    }
    if (switcher_) {
        f.disc(60.0F, static_cast<float>(kColumnIconY[2]), 46.0F, kText, 0.14F);
    }
    const bool flash = hazardOn() && ((static_cast<int>(time_ / kBlinkHalfS) % 2) == 0);   // hazard: red; flashes when on, as the truck and the cluster
    Colour hazard = kRed;
    if (hazardOn()) {
        hazard = flash ? rgb(255U, 70U, 70U) : rgb(150U, 20U, 20U);
    }
    f.disc(60.0F, static_cast<float>(kHazardCy), 46.0F, hazard);
    iconHazard(f, 60, kHazardCy, rgb(255U, 255U, 255U));
}

bool Infotainment::takeHazardRequest(std::uint32_t& word) noexcept
{
    if (!hazardWaiting_) {
        return false;
    }
    hazardWaiting_ = false;
    word = hazardWord_;
    return true;
}

void Infotainment::drawBar(const Canvas& f) const
{
    for (int i = 0; i < kAppCount; ++i) {
        const int x = slotX(i) + kSlotInset;
        const int y = kBarY + kSlotInset;
        const int w = slotWidth() - (2 * kSlotInset);
        const int h = kHeight - kBarY - (2 * kSlotInset);
        if (current_ == i) {
            f.frame(x, y, w, h, 3, kSelected);
        }
        if (open_[static_cast<std::size_t>(i)]) {                                  // a mark under an open application
            f.rect((x + (w / 2)) - 14, (y + h) - 8, 28, 4, (current_ == i) ? kSelected : kDim);
        }
    }
}

void Infotainment::drawHome(const Canvas& f) const
{
    const float cx = static_cast<float>(kAreaX + (kAreaWidth / 2));
    const float cy = 330.0F;                                                       // a small animation: rings that grow and fade
    for (int i = 0; i < 5; ++i) {
        const double p = std::fmod((time_ * 0.35) + (static_cast<double>(i) * 0.2), 1.0);
        f.fullRing(cx, cy, static_cast<float>(40.0 + (230.0 * p)), static_cast<float>(43.0 + (230.0 * p)), kSelected, static_cast<float>(0.85 * (1.0 - p)));
    }
    fonts_.title.drawCentered(f, cx, cy, kText, "SDV demonstrator");
    fonts_.sub.drawCentered(f, cx, cy + 40.0F, kDim, "home screen: a placeholder for an image or an animation");
    drawCruiseButton(f);
}

/* A round button with a dial and its needle; ringed green with the set speed while cruise control is on. */
void Infotainment::drawCruiseButton(const Canvas& f) const
{
    const CruiseData& data = cruise_.data();
    const bool on = data.current && data.active;
    const Colour ring = on ? rgb(70U, 210U, 110U) : kDim;
    const float x = static_cast<float>(kCruiseIconX);
    const float y = static_cast<float>(kCruiseIconY);
    f.disc(x, y, static_cast<float>(kCruiseIconR), kPanelDark);
    f.fullRing(x, y, static_cast<float>(kCruiseIconR - 4), static_cast<float>(kCruiseIconR), ring);
    f.ring(kCruiseIconX, kCruiseIconY - 8, 22.0F, 26.0F, 150.0F, 390.0F, kText);
    f.line(x, y - 8.0F, x + 13.0F, y - 22.0F, 3.0F, on ? ring : kText);
    f.disc(x, y - 8.0F, 4.0F, kText);
    TextBuffer<16> label;
    if (on) {
        label.appendInt(static_cast<int>(data.setKmh)).append(" km/h");
    } else {
        label.append("Cruise");
    }
    fonts_.sub.drawCentered(f, x, y + 34.0F, on ? ring : kText, label.c_str());
}

void Infotainment::drawSwitcher(const Canvas& f) const
{
    f.rect(kAreaX, 0, kAreaWidth, kBarY, kBackground);
    static_cast<void>(fonts_.title.draw(f, static_cast<float>(kAreaX + 30), 56.0F, kText, "Open applications"));
    int k = 0;
    for (int i = 0; i < kAppCount; ++i) {
        if (!open_[static_cast<std::size_t>(i)]) {
            continue;
        }
        const int x = cardX(k);
        ++k;
        f.rect(x, kCardY, kCardW, kCardH, kPanel);
        f.frame(x, kCardY, kCardW, kCardH, 3, (current_ == i) ? kSelected : kDim);
        fonts_.item.drawCentered(f, static_cast<float>(x + (kCardW / 2)), static_cast<float>(kCardY + (kCardH / 2) + 10), kText, appName(i));
        const float mx = static_cast<float>(x + kCardW - 28);                       // the close mark
        const float my = static_cast<float>(kCardY + 28);
        f.line(mx - 8.0F, my - 8.0F, mx + 8.0F, my + 8.0F, 3.0F, kDim);
        f.line(mx - 8.0F, my + 8.0F, mx + 8.0F, my - 8.0F, 3.0F, kDim);
    }
    if (k == 0) {
        fonts_.item.drawCentered(f, static_cast<float>(kAreaX + (kAreaWidth / 2)), 330.0F, kDim, "no applications open");
    }
}

void Infotainment::draw(const Canvas& f) const
{
    if (switcher_) {
        drawSwitcher(f);
    } else if (current_ >= 0) {
        apps_[static_cast<std::size_t>(current_)]->draw(f, fonts_, time_);
    } else if (cruiseShown_) {
        cruise_.draw(f, fonts_, time_);
    } else {
        drawHome(f);
    }
    drawBar(f);
    drawColumn(f);
    if (touchDown_) {                                                              // the touch, as Linux parsed it
        f.fullRing(static_cast<float>(touchX_), static_cast<float>(touchY_), 14.0F, 17.0F, kAccent, 0.9F);
    }
}

}  // namespace sdv::ui
