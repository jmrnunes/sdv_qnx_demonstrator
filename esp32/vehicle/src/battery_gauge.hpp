/* The vehicle's fuel gauge and what a low pack takes away (C++17, no Arduino calls, so the laptop test uses it). The gauge shows the power that may be used:
 * 0 % is the voltage at which the motor is no longer driven, not an empty pack. It is a straight line between two voltages of an averaged reading, an estimate.
 *
 *   gauge at or below 20 %   low: the driver is warned
 *   gauge at or below 10 %   limited: the throttle is capped
 *   gauge at 0 %             empty: no motor drive. Kept until the board is restarted with a recovered pack, since a pack's voltage rises again once the load is
 *                            gone; the caller keeps that over a restart (latched())
 *
 * A stage is entered or left only after the gauge has asked for it for a while. The thresholds and times are chosen, not measured on a discharge of the pack. */
#pragma once

#include <cstdint>

namespace sdv::vehicle {

constexpr float kGaugeEmptyV = 6.8F;             // 0 %: 3.4 V a cell
constexpr float kGaugeFullV = 8.4F;              // 100 %
constexpr float kPackPresentV = 3.0F;            // less than this on the monitor: no pack
constexpr float kPackRecoveredV = 7.2F;          // a pack at least this high at a restart ends the empty state
constexpr float kAverageS = 20.0F;               // time constant of the running average
constexpr float kShownStepPct = 1.0F;            // the gauge moves when the average is farther than this from it
constexpr int kLowPct = 20;
constexpr int kLimitedPct = 10;
constexpr int kStageBackPct = 3;                 // a stage is left only this far above where it is entered
constexpr uint32_t kStageHoldMs = 5000;
constexpr uint8_t kLimitedThrottlePct = 40;      // the most throttle while limited

enum class BatteryStage : uint8_t { Normal, Low, Limited, Empty };

class BatteryGauge {
public:
    /* `latched`: the pack was found empty before this restart. The first reading of a pack decides whether that still holds. */
    explicit BatteryGauge(bool latched = false) : latched_(latched) {}

    /* A reading of the pack's voltage. A failed reading is not to be passed on. */
    void reading(float volts, uint32_t nowMs);

    bool present() const { return present_; }
    /* Usable power, 0 to 100; 0 once empty. */
    uint8_t percent() const { return latched_ ? 0 : static_cast<uint8_t>(shownPct_); }
    BatteryStage stage() const { return latched_ ? BatteryStage::Empty : stage_; }
    bool latched() const { return latched_; }
    /* The throttle the vehicle may apply of what is demanded. */
    uint8_t allowedThrottle(uint8_t demandedPct) const;

private:
    BatteryStage wanted() const;

    bool present_ = false;
    bool latched_ = false;
    bool decided_ = false;           // the first pack since the restart has been judged
    float averageV_ = 0.0F;
    int shownPct_ = 0;
    BatteryStage stage_ = BatteryStage::Normal;
    uint32_t lastMs_ = 0;
    BatteryStage pending_ = BatteryStage::Normal;
    uint32_t pendingSinceMs_ = 0;
};

}  // namespace sdv::vehicle
