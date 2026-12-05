/* See cruise_app.hpp. */
#include "cruise_app.hpp"

#include <algorithm>
#include <array>

#include "../../tests/shm_vehicle.h"
#include "../common/text.hpp"
#include "calibration_values.hpp"
#include "fonts.hpp"

namespace sdv::ui {

namespace {

namespace cal = sdv::calibration;

constexpr unsigned kFollowing = 0x01U;   // CruiseReport's flags
constexpr unsigned kClimbing = 0x02U;
constexpr unsigned kCharging = 0x04U;
constexpr double kAnswerS = 1.0;         // a proposed speed is waited for this long
constexpr int kCentre = 560;             // of the speeds and the button
constexpr Colour kGreen = rgb(70U, 210U, 110U);

/* CruiseEnd, as the reason of an end or a refusal; empty for what needs none. */
const char* whyText(unsigned why) noexcept
{
    static constexpr std::array<const char*, 12> kTexts{{"", "switched off", "the brake", "not in Drive", "emergency braking", "the stability control", "vehicle or remote data lost",
                                                         "emergency braking cannot see", "too slow", "too fast", "the speed could not be held", ""}};
    return (why < kTexts.size()) ? kTexts[why] : "";
}

/* What to say of the newest end or refusal; `wasOn`: cruise control was on before it. */
TextBuffer<64> eventText(unsigned why, bool wasOn, bool isOn) noexcept
{
    TextBuffer<64> text;
    if (isOn) {
        text.append("speed not taken");
    } else if (why == 1U) {
        text.append(whyText(why));
    } else {
        text.append(wasOn ? "ended: " : "not set: ").append(whyText(why));
    }
    return text;
}

void arrow(const Canvas& f, int y, bool up, bool enabled)
{
    f.rect(CruiseApp::kArrowX, y, CruiseApp::kArrowW, CruiseApp::kArrowH, kPanel);
    const float cx = static_cast<float>(CruiseApp::kArrowX + (CruiseApp::kArrowW / 2));
    const float cy = static_cast<float>(y + (CruiseApp::kArrowH / 2));
    const float tip = up ? -36.0F : 36.0F;
    f.triangle(cx, cy + tip, cx - 46.0F, cy - tip, cx + 46.0F, cy - tip, enabled ? kText : kDim);
}

}  // namespace

void CruiseApp::propose(unsigned what, unsigned kmh) noexcept
{
    number_ = (number_ % 0xFFFFU) + 1U;
    word_ = (number_ << 16U) | (what << 8U) | (kmh & 0xFFU);
    waiting_ = true;
}

void CruiseApp::activate() noexcept
{
    if (!data_.active) {
        propose(SHM_CRUISE_ON, 0U);
    }
}

bool CruiseApp::takeProposal(std::uint32_t& word) noexcept
{
    if (!waiting_) {
        return false;
    }
    waiting_ = false;
    word = word_;
    return true;
}

void CruiseApp::setData(const CruiseData& data) noexcept
{
    if (data.current && data_.current && (data.events != data_.events)) {
        noted_ = true;
        notedWasOn_ = data_.active;
        notedAt_ = now_;
    }
    data_ = data;
    if (!data_.current || !data_.active) {
        pendingKmh_ = 0;
        sent_ = false;
    }
}

void CruiseApp::count(int step) noexcept
{
    if (!data_.current || !data_.active) {
        return;
    }
    const int set = static_cast<int>(data_.setKmh);
    const int from = (pendingKmh_ != 0) ? pendingKmh_ : set;
    const int most = static_cast<int>(cal::kCruiseSuggestMaxKmh);
    const int low = std::max(static_cast<int>(cal::kCruiseMinKmh), set - most);
    const int high = std::min(static_cast<int>(cal::kCruiseMaxKmh), set + most);
    pendingKmh_ = std::min(std::max(from + step, low), high);
    changedAt_ = now_;
    sent_ = false;
}

bool CruiseApp::touchDown(int x, int y)
{
    if (inside(x, y, kArrowX, kUpY, kArrowW, kArrowH)) {
        count(kStepKmh);
    } else if (inside(x, y, kArrowX, kDownY, kArrowW, kArrowH)) {
        count(-kStepKmh);
    } else if (inside(x, y, kButtonX, kButtonY, kButtonW, kButtonH)) {
        if (data_.active) {
            propose(SHM_CRUISE_OFF, 0U);
        } else {
            activate();
        }
    } else {
        // nothing there
    }
    return false;
}

void CruiseApp::touchMove(int /*x*/, int /*y*/) {}
void CruiseApp::touchUp() {}

void CruiseApp::tick(double now, double /*dt*/)
{
    now_ = now;
    if (noted_ && ((now_ - notedAt_) > kNoteS)) {
        noted_ = false;
    }
    if (pendingKmh_ == 0) {
        return;
    }
    if (!sent_ && ((now_ - changedAt_) >= kProposeAfterS)) {
        if (pendingKmh_ != static_cast<int>(data_.setKmh)) {
            propose(SHM_CRUISE_SPEED, static_cast<unsigned>(pendingKmh_));
        }
        sent_ = true;
        sentAt_ = now_;
    }
    if (sent_ && ((pendingKmh_ == static_cast<int>(data_.setKmh)) || ((now_ - sentAt_) > kAnswerS))) {
        pendingKmh_ = 0;
        sent_ = false;
    }
}

void CruiseApp::draw(const Canvas& f, const Fonts& fonts, double time) const
{
    static_cast<void>(fonts.title.draw(f, static_cast<float>(kAreaX + 30), 56.0F, kText, "Cruise control"));
    const float cx = static_cast<float>(kCentre);
    const bool on = data_.current && data_.active;
    TextBuffer<48> speed;
    if (data_.current) {
        speed.appendInt(static_cast<int>(data_.speedKmh)).append(" km/h");
    } else {
        speed.append("--");
    }
    fonts.sub.drawCentered(f, cx, 160.0F, kDim, "speed now");
    fonts.num.drawCentered(f, cx, 215.0F, kText, speed.c_str());
    fonts.sub.drawCentered(f, cx, 300.0F, kDim, (pendingKmh_ != 0) ? "new speed" : "set speed");
    TextBuffer<48> set;
    if (pendingKmh_ != 0) {
        set.appendInt(pendingKmh_).append(" km/h");
    } else if (on) {
        set.appendInt(static_cast<int>(data_.setKmh)).append(" km/h");
    } else {
        set.append("off");
    }
    const bool dark = (pendingKmh_ != 0) && !sent_ && ((static_cast<int>(time * 3.0) % 2) != 0);   // a speed not yet taken over blinks
    if (!dark) {
        fonts.num.drawCentered(f, cx, 355.0F, (pendingKmh_ != 0) ? kAccent : (on ? kGreen : kDim), set.c_str());
    }
    TextBuffer<64> line;
    Colour colour = kDim;
    if (!data_.current) {
        line.append("no data from the vehicle");
    } else if (noted_) {
        line.append(eventText(data_.why, notedWasOn_, on).c_str());
        colour = kAccent;
    } else if (on && ((data_.flags & kCharging) != 0U)) {
        line.append("CHARGING - going downhill");
        colour = kGreen;
    } else if (on && ((data_.flags & kFollowing) != 0U)) {
        line.append("following a slower vehicle: ").appendInt(static_cast<int>(data_.targetKmh)).append(" km/h");
        colour = kAccent;
    } else if (on && ((data_.flags & kClimbing) != 0U)) {
        line.append("saving energy uphill: ").appendInt(static_cast<int>(data_.targetKmh)).append(" km/h");
        colour = kGreen;
    } else if (on) {
        line.append("holding; the brake ends it");
    } else {
        line.append("the arrows work while it is on");
    }
    fonts.item.drawCentered(f, cx, 480.0F, colour, line.c_str());
    arrow(f, kUpY, true, on);
    arrow(f, kDownY, false, on);
    f.rect(kButtonX, kButtonY, kButtonW, kButtonH, on ? kPanel : kSelected);
    fonts.item.drawCentered(f, static_cast<float>(kButtonX + (kButtonW / 2)), static_cast<float>(kButtonY + (kButtonH / 2)), kText, on ? "Switch off" : "Switch on");
}

}  // namespace sdv::ui
