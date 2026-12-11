/* See rear_app.hpp. */
#include "rear_app.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "../common/text.hpp"
#include "../common/util.hpp"
#include "fonts.hpp"

namespace sdv::ui {

namespace {

constexpr Colour kGreen = rgb(70U, 210U, 110U);
constexpr int kTruckCx = 400;            // the view from above: the vehicle's centre on the screen
constexpr int kTruckCy = 380;
constexpr float kAxleHalf = 150.0F;      // from the centre to each axle, px
constexpr float kTrackHalf = 95.0F;      // from the centre line to each wheel, px
constexpr float kWheelHalf = 32.0F;      // half a wheel's length, px

/* 0.1 degree as text with one decimal and the sign, e.g. "-12.5". */
template <std::size_t N>
void appendDeciDeg(TextBuffer<N>& text, int deciDeg)
{
    const int size = (deciDeg < 0) ? -deciDeg : deciDeg;
    if (deciDeg < 0) {
        text.append("-");
    }
    text.appendInt(size / 10).append(".").appendInt(size % 10).append(" deg");
}

/* A wheel seen from above, turned by `deciDeg` (positive left: its front end to the left of the vehicle, which points up the screen). */
void wheel(const Canvas& f, float cx, float cy, int deciDeg, Colour colour)
{
    const double rad = (static_cast<double>(deciDeg) / 10.0) * (kPi / 180.0);
    const float dx = static_cast<float>(-std::sin(rad)) * kWheelHalf;
    const float dy = static_cast<float>(-std::cos(rad)) * kWheelHalf;
    f.line(cx - dx, cy - dy, cx + dx, cy + dy, 18.0F, colour);
}

}  // namespace

double rearFade(double speedKmh) noexcept
{
    if (speedKmh <= kRearFullUpToKmh) {
        return 1.0;
    }
    if (speedKmh >= kRearNoneFromKmh) {
        return 0.0;
    }
    return (kRearNoneFromKmh - speedKmh) / (kRearNoneFromKmh - kRearFullUpToKmh);
}

std::int16_t rearAngleDeciDeg(int frontDeciDeg, double speedKmh, int sharePct) noexcept
{
    const int share = std::clamp(sharePct, kRearShareMinPct, kRearShareMaxPct);
    const double rear = -(static_cast<double>(share) / 100.0) * rearFade(speedKmh) * static_cast<double>(frontDeciDeg);
    return static_cast<std::int16_t>(std::lround(rear));
}

void RearApp::setData(const RearData& data) noexcept
{
    data_ = data;
    if (!data_.speedCurrent) {
        damped_ = false;   // when the speed comes back, the damper starts from it
    }
}

bool RearApp::takeRequest(std::int16_t& angleDeciDeg, std::uint32_t& motionCounter) noexcept
{
    if (!on_ || !data_.current || !damped_ || ((data_.motionCounter == answered_) && (data_.frontDeciDeg == answeredFront_))) {
        return false;
    }
    answered_ = data_.motionCounter;
    answeredFront_ = data_.frontDeciDeg;
    angleDeciDeg = rearAngleDeciDeg(data_.frontDeciDeg, dampedKmh_, sharePct_);
    motionCounter = data_.motionCounter;
    return true;
}

void RearApp::slide(int x) noexcept
{
    const double k = std::clamp(static_cast<double>(x - kSliderX) / static_cast<double>(kSliderW), 0.0, 1.0);
    sharePct_ = kRearShareMinPct + static_cast<int>(std::lround(k * static_cast<double>(kRearShareMaxPct - kRearShareMinPct)));
}

bool RearApp::touchDown(int x, int y)
{
    if (!settable()) {
        return false;   // only in P
    }
    if (inside(x, y, kSwitchX, kSwitchY, kSwitchW, kSwitchH)) {
        on_ = !on_;
        return false;
    }
    if (inside(x, y, kSliderX, kSliderY, kSliderW, kSliderH)) {
        sliding_ = true;
        slide(x);
        return true;
    }
    return false;
}

void RearApp::touchMove(int x, int /*y*/)
{
    if (sliding_ && settable()) {
        slide(x);
    }
}

void RearApp::touchUp()
{
    sliding_ = false;
}

void RearApp::tick(double /*now*/, double dt)
{
    if (!data_.speedCurrent) {
        return;
    }
    const double speed = static_cast<double>(data_.speedKmh);
    if (!damped_) {
        damped_ = true;
        dampedKmh_ = speed;
        return;
    }
    const double share = (dt > 0.0) ? (dt / (kRearSpeedFilterS + dt)) : 0.0;
    dampedKmh_ += share * (speed - dampedKmh_);
}

void RearApp::drawWheels(const Canvas& f, const Fonts& fonts) const
{
    const float cx = static_cast<float>(kTruckCx);
    const float cy = static_cast<float>(kTruckCy);
    f.rect(kTruckCx - 70, kTruckCy - 200, 140, 400, kPanel);   // the body
    f.line(cx, cy - kAxleHalf, cx, cy + kAxleHalf, 4.0F, kPanelDark);
    f.line(cx - kTrackHalf, cy - kAxleHalf, cx + kTrackHalf, cy - kAxleHalf, 4.0F, kDim);
    f.line(cx - kTrackHalf, cy + kAxleHalf, cx + kTrackHalf, cy + kAxleHalf, 4.0F, kDim);
    f.triangle(cx, cy - 190.0F, cx - 18.0F, cy - 160.0F, cx + 18.0F, cy - 160.0F, kText);   // which way is forward
    const int front = data_.current ? data_.frontDeciDeg : 0;
    const int rear = data_.current ? data_.appliedDeciDeg : 0;
    for (const float side : {-kTrackHalf, kTrackHalf}) {
        wheel(f, cx + side, cy - kAxleHalf, front, kText);
        wheel(f, cx + side, cy + kAxleHalf, rear, data_.applying ? kGreen : kDim);
    }
    TextBuffer<48> text;
    text.append("front ");
    appendDeciDeg(text, front);
    fonts.sub.drawCentered(f, cx, cy - 230.0F, kText, text.c_str());
    TextBuffer<48> back;
    back.append("rear ");
    appendDeciDeg(back, rear);
    fonts.sub.drawCentered(f, cx, cy + 230.0F, data_.applying ? kGreen : kDim, back.c_str());
}

void RearApp::drawControls(const Canvas& f, const Fonts& fonts) const
{
    const bool settings = settable();
    const Colour enabled = settings ? kText : kDim;
    f.rect(kSwitchX, kSwitchY, kSwitchW, kSwitchH, on_ ? (settings ? kSelected : kPanel) : kPanelDark);
    f.frame(kSwitchX, kSwitchY, kSwitchW, kSwitchH, 2, on_ ? kSelected : kPanel);
    fonts.item.drawCentered(f, static_cast<float>(kSwitchX + (kSwitchW / 2)), static_cast<float>(kSwitchY + (kSwitchH / 2)), enabled, on_ ? "On" : "Off");

    const float trackY = static_cast<float>(kSliderY + (kSliderH / 2));
    const double k = static_cast<double>(sharePct_ - kRearShareMinPct) / static_cast<double>(kRearShareMaxPct - kRearShareMinPct);
    const float knob = static_cast<float>(kSliderX) + static_cast<float>(k * static_cast<double>(kSliderW));
    f.line(static_cast<float>(kSliderX), trackY, static_cast<float>(kSliderX + kSliderW), trackY, 6.0F, kPanel);
    f.line(static_cast<float>(kSliderX), trackY, knob, trackY, 6.0F, settings ? kSelected : kDim);
    f.disc(knob, trackY, 18.0F, enabled);
    TextBuffer<64> share;
    share.append("rear: ").appendInt(sharePct_).append(" % of the front, opposite");
    fonts.sub.drawCentered(f, static_cast<float>(kSliderX + (kSliderW / 2)), static_cast<float>(kSliderY - 20), enabled, share.c_str());
    fonts.note.drawCentered(f, static_cast<float>(kSliderX), static_cast<float>(kSliderY + kSliderH + 10), kDim, "1/3");
    fonts.note.drawCentered(f, static_cast<float>(kSliderX + kSliderW), static_cast<float>(kSliderY + kSliderH + 10), kDim, "1/1");

    const float x = static_cast<float>(kSliderX + (kSliderW / 2));
    if (!settings) {
        fonts.item.drawCentered(f, x, 480.0F, kAccent, data_.current ? "settings only in P" : "no data from the vehicle");
    }
    TextBuffer<64> speed;
    speed.append("speed ").appendInt(static_cast<int>(std::lround(dampedKmh_))).append(" km/h: ").appendInt(static_cast<int>(std::lround(100.0 * rearFade(dampedKmh_))));
    speed.append(" % of the setting");
    fonts.sub.drawCentered(f, x, 540.0F, damped_ ? kText : kDim, damped_ ? speed.c_str() : "speed not known");
    TextBuffer<64> core;
    if (data_.applying) {
        core.append("applied by the safety core, round trip ").appendInt(static_cast<int>(data_.ageMs)).append(" ms");
    } else {
        core.append(on_ ? "not applied: rear centred by the safety core" : "off: rear centred");
    }
    fonts.sub.drawCentered(f, x, 590.0F, data_.applying ? kGreen : kDim, core.c_str());
    fonts.note.drawCentered(f, x, 640.0F, kDim, "full up to 25 km/h, none from 40 km/h; the stability control overrides it");
}

void RearApp::draw(const Canvas& f, const Fonts& fonts, double /*time*/) const
{
    static_cast<void>(fonts.title.draw(f, static_cast<float>(kAreaX + 30), 56.0F, kText, "Rear steering"));
    drawWheels(f, fonts);
    drawControls(f, fonts);
}

}  // namespace sdv::ui
