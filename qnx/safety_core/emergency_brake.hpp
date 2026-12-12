/* Automatic emergency braking (docs/architecture/emergency_braking.md; C++17, no operating system, no heap). Since 2026-12-12 (decided by the author) it does
 * not assume that the obstacle stands still: it judges by how fast the obstacle comes closer (closing_speed.hpp), measured from its distance. That measure
 * is trusted only once the obstacle has kept its distance (or drawn away) for aeb.steady_s; until then the larger of own speed and the measure is used, so an
 * obstacle that approaches is judged as standing still, or faster (the floor test of 2026-12-12: the distances lagged the truck's movement). In the direction
 * of travel, in three steps:
 *   - gap: closer than the closing speed x aeb.gap_s plus the margin, the throttle is cut (a slower vehicle ahead, one coming towards us; one at the
 *     same speed closes at 0: only the margin applies; decided by the author on 2026-12-12);
 *   - progressive brake, inside the gap only: the brake share is the deceleration needed to stop with the margin left, closing speed^2 / (2 x (distance - margin - closing
 *     speed x reaction time)), over the full deceleration; it rises at most aeb.brake_rise_pct_per_s, and jumps to full when the full deceleration is needed;
 *   - too close: within the margin, full brake whatever the closing speed; once acting, an obstacle within 1.5 margins holds the vehicle, standing too.
 * Each starts after so many close samples in a row, and all end once the path has been clear for aeb.clear_s: an obstacle that draws away or goes gives the
 * vehicle back. The driver overrides a braking by pumping the throttle twice above where it was when the braking began (x to 1.3 x and back, twice); it then
 * stays off for the override time and comes back by itself. Before it acts it says that it is about to: the obstacle is within a calibrated multiple of the
 * distance at which the first action starts, or closer than a calibrated time before it, at the closing speed (docs/architecture/driver_warnings.md; the override
 * silences the warning too). All quantities are full-size, as the vehicle sends them. Parameters come from config/calibration_values.hpp, most of them guesses. */
#ifndef SDV_CORE_EMERGENCY_BRAKE_HPP
#define SDV_CORE_EMERGENCY_BRAKE_HPP
#include <array>
#include <cstdint>

#include "closing_speed.hpp"

namespace sdv::core {

struct BrakeInput {
    std::uint64_t nowMs = 0U;
    bool dataValid = false;                 // the vehicle's speed and distances are current and marked valid
    std::uint32_t counter = 0U;             // of the sample, to tell a new one
    float speedMps = 0.0F;
    std::array<float, 4U> cornerM{};        // front left, front right, rear left, rear right; a value out of range means nothing there
    std::uint8_t gear = 'P';
    bool throttleKnown = false;             // the driver's demand is current
    std::uint8_t throttlePct = 0U;
};

struct BrakeOutput {
    bool braking = false;          // braking for an obstacle (brakePct above 0), no throttle
    std::uint8_t brakePct = 0U;    // how much
    bool throttleCut = false;      // no throttle (within the gap, or braking)
    bool unavailable = true;       // the function cannot see the path, and the driver is to be told
    bool warning = false;          // not braking yet, but about to: the driver is to be warned
};

/* The throttle that counts as the top of a pump, for a throttle of `held` percent when the braking began: pumped above it by the calibrated share (full throttle
 * at most), less the margin, and always clear of the margin around `held`, so that an unsteady trigger never counts. 0 if there is no override from there. */
std::uint8_t pumpTopPct(std::uint8_t held) noexcept;

/* The distance needed to stop from `speedMps` at the full deceleration. */
float stoppingDistanceM(float speedMps) noexcept;

/* The share of the full deceleration (0 and up; 1 or more: full, or too late) needed to stop within `distanceM`, the margin left, at a closing speed of
 * `closingMps` (0 for an obstacle that does not come closer). */
float brakeShareNeeded(float closingMps, float distanceM) noexcept;

/* The distance at which the first action starts for an obstacle closing at `closingMps`: the gap's edge, or the stopping distance if farther. */
float actionDistanceM(float closingMps) noexcept;

/* The distance within which an obstacle closing at `closingMps` is warned of: a calibrated multiple of the action distance, or a calibrated time before it. */
float warningDistanceM(float closingMps) noexcept;

class EmergencyBrake {
public:
    BrakeOutput step(const BrakeInput& input) noexcept;

private:
    void watchOverride(const BrakeInput& input) noexcept;
    void watchWarning(const BrakeInput& input, float distance, float closingMps) noexcept;   // for a new sample
    void judge(const BrakeInput& input) noexcept;                                            // for a new sample

    bool braking_ = false;        // brakePct_ above 0
    bool acting_ = false;         // cutting the throttle and braking as targetPct_ says
    float brakePct_ = 0.0F;       // the brake as it rises towards targetPct_
    float targetPct_ = 0.0F;
    bool urgent_ = false;         // the target is reached at once
    bool cut_ = false;            // within the gap
    std::uint64_t lastMs_ = 0U;
    ClosingSpeed closing_{kClosingRangeM, true};   // a single wild reading does not restart the measure
    std::uint64_t steadySinceMs_ = 0U;   // since when the obstacle has kept its distance; 0: it has not
    static constexpr float kClosingRangeM = 40.0F;   // farther obstacles are not measured: they cannot be within the gap or the brake at the speeds driven
    std::uint32_t counter_ = 0U;
    bool haveSample_ = false;
    std::uint32_t closeSamples_ = 0U;
    std::uint64_t clearSinceMs_ = 0U;
    bool warning_ = false;
    std::uint32_t warnSamples_ = 0U;
    std::uint64_t warnClearSinceMs_ = 0U;
    /* Where the driver is in the override: waiting to be back at the held throttle, then top, back, top, back. */
    enum class Pumping : std::uint8_t { AwayFromHeld, FirstRise, FirstReturn, SecondRise, SecondReturn };
    Pumping pumping_ = Pumping::AwayFromHeld;
    std::uint8_t heldPct_ = 0U;           // the throttle when the braking began
    std::uint64_t sequenceFromMs_ = 0U;   // when the first pump reached its top
    std::uint64_t overrideUntilMs_ = 0U;
};

}  // namespace sdv::core
#endif
