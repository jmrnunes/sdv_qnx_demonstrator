/* See battery_gauge.hpp. */
#include "battery_gauge.hpp"

namespace sdv::vehicle {

namespace {

float usablePct(float volts)
{
    const float pct = 100.0F * (volts - kGaugeEmptyV) / (kGaugeFullV - kGaugeEmptyV);
    return (pct < 0.0F) ? 0.0F : ((pct > 100.0F) ? 100.0F : pct);
}

}  // namespace

void BatteryGauge::reading(float volts, uint32_t nowMs)
{
    if (volts < kPackPresentV) {   // no pack: the next one starts afresh; an empty state stays
        present_ = false;
        stage_ = BatteryStage::Normal;
        pending_ = BatteryStage::Normal;
        return;
    }
    if (!decided_) {
        decided_ = true;
        latched_ = latched_ && (volts < kPackRecoveredV);
    }
    if (!present_) {
        present_ = true;
        averageV_ = volts;
        shownPct_ = static_cast<int>(usablePct(volts) + 0.5F);
        pendingSinceMs_ = nowMs;
    } else {
        const float stepS = static_cast<float>(nowMs - lastMs_) / 1000.0F;
        averageV_ += (volts - averageV_) * (stepS / (kAverageS + stepS));
        const float pct = usablePct(averageV_);
        const float off = pct - static_cast<float>(shownPct_);
        if ((off > kShownStepPct) || (off < -kShownStepPct) || (pct <= 0.0F) || (pct >= 100.0F)) {
            shownPct_ = static_cast<int>(pct + 0.5F);
        }
    }
    lastMs_ = nowMs;

    const BatteryStage next = wanted();
    if (next != pending_) {
        pending_ = next;
        pendingSinceMs_ = nowMs;
    }
    if ((pending_ != stage_) && ((nowMs - pendingSinceMs_) >= kStageHoldMs)) {
        stage_ = pending_;
        latched_ = latched_ || (stage_ == BatteryStage::Empty);
    }
}

BatteryStage BatteryGauge::wanted() const
{
    const int backLow = (stage_ >= BatteryStage::Low) ? kStageBackPct : 0;
    const int backLimited = (stage_ >= BatteryStage::Limited) ? kStageBackPct : 0;
    if (shownPct_ <= 0) {
        return BatteryStage::Empty;
    }
    if (shownPct_ <= (kLimitedPct + backLimited)) {
        return BatteryStage::Limited;
    }
    return (shownPct_ <= (kLowPct + backLow)) ? BatteryStage::Low : BatteryStage::Normal;
}

uint8_t BatteryGauge::allowedThrottle(uint8_t demandedPct) const
{
    switch (stage()) {
        case BatteryStage::Empty:
            return 0;
        case BatteryStage::Limited:
            return (demandedPct < kLimitedThrottlePct) ? demandedPct : kLimitedThrottlePct;
        case BatteryStage::Normal:
        case BatteryStage::Low:
            break;
    }
    return demandedPct;
}

}  // namespace sdv::vehicle
