/* See control_mapping.hpp. */
#include "control_mapping.hpp"

namespace sdv::remote {

namespace {

int clampPct(long pct)
{
    return (pct > 100) ? 100 : ((pct < 0) ? 0 : static_cast<int>(pct));
}

bool within(int raw, int a, int b)
{
    const int low = (a < b) ? a : b;
    const int high = (a < b) ? b : a;
    return (raw >= (low - kSpanMargin)) && (raw <= (high + kSpanMargin));
}

}  // namespace

void Average::add(int raw)
{
    samples_[next_] = raw;
    next_ = (next_ + 1U) % kAverageSamples;
    if (count_ < kAverageSamples) {
        ++count_;
    }
}

int Average::value() const
{
    long sum = 0;
    for (size_t i = 0; i < count_; ++i) {
        sum += samples_[i];
    }
    return (count_ == 0) ? 0 : static_cast<int>(sum / static_cast<long>(count_));
}

int steeringPct(int raw, bool& ok)
{
    ok = within(raw, kSteeringRightEnd, kSteeringLeftEnd);
    if (!ok) {
        return 0;
    }
    const int pct = (raw <= kSteeringCentre) ? clampPct(static_cast<long>(kSteeringCentre - raw) * 100 / (kSteeringCentre - kSteeringRightEnd))
                                             : -clampPct(static_cast<long>(raw - kSteeringCentre) * 100 / (kSteeringLeftEnd - kSteeringCentre));
    return ((pct <= kSteeringDeadPct) && (pct >= -kSteeringDeadPct)) ? 0 : pct;
}

int trimPct(int raw, bool& ok)
{
    ok = true;
    const int pct = (raw >= kTrimCentre) ? clampPct(static_cast<long>(raw - kTrimCentre) * 100 / (kTrimRightEnd - kTrimCentre))
                                         : -clampPct(static_cast<long>(kTrimCentre - raw) * 100 / (kTrimCentre - kTrimLeftEnd));
    return ((pct <= kTrimDeadPct) && (pct >= -kTrimDeadPct)) ? 0 : pct;
}

void pedalPct(int raw, int& throttle, int& brake, bool& ok)
{
    throttle = 0;
    brake = 0;
    ok = within(raw, kThrottleEnd, kBrakeEnd);
    if (!ok) {
        return;
    }
    if (raw <= kPedalRest) {
        throttle = clampPct(static_cast<long>(kPedalRest - raw) * 100 / (kPedalRest - kThrottleEnd));
    } else {
        brake = clampPct(static_cast<long>(raw - kPedalRest) * 100 / (kBrakeEnd - kPedalRest));
    }
    throttle = (throttle <= kPedalDeadPct) ? 0 : throttle;
    brake = (brake <= kPedalDeadPct) ? 0 : brake;
}

char gearOf(int raw, bool& ok)
{
    ok = within(raw, kGearLevels.front(), kGearLevels.back());
    if (!ok) {
        return 'P';
    }
    static constexpr char kNames[4] = {'P', 'R', 'N', 'D'};
    size_t gear = 0;
    while ((gear + 1U < kGearLevels.size()) && (raw > ((kGearLevels[gear] + kGearLevels[gear + 1U]) / 2))) {
        ++gear;
    }
    return kNames[gear];
}

void GearSelector::update(int raw, bool fresh, uint32_t nowMs)
{
    bool ok = false;
    const char zone = gearOf(raw, ok);
    if (!(fresh && ok)) {
        candidate_ = gear_;
        return;
    }
    if (zone == gear_) {
        candidate_ = gear_;
    } else if (zone != candidate_) {
        candidate_ = zone;
        sinceMs_ = nowMs;
    } else if ((nowMs - sinceMs_) >= kGearHoldMs) {
        gear_ = zone;
    }
}

}  // namespace sdv::remote
