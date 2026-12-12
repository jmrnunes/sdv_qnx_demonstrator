/* Automatic emergency braking (docs/architecture/emergency_braking.md; C++17, no operating system, no heap). A staged response, decided by the author on
 * 2026-12-12, from one number: the share of the full deceleration it would take to stop now, with the margin left, from own speed and the distance to the
 * obstacle in the direction of travel (brakeShareNeeded). At each speed that is a curve over distance:
 *   - below aeb.warn_share nothing;
 *   - from aeb.warn_share (and at least aeb.warn_lead_s before the brake starts) the driver is warned;
 *   - from aeb.ease_share the throttle is eased in proportion, all of it gone at aeb.brake_share;
 *   - from aeb.brake_share the brake rises in proportion, full at a share of 1 (the stopping distance);
 *   - within the margin, full brake.
 * Nothing acts while the vehicle stands. The throttle is taken away at most aeb.ease_down_per_s and given back at most aeb.ease_up_per_s; the brake rises at
 * most aeb.brake_rise_pct_per_s unless the full deceleration is needed, and falls at once. Each starts after so many close samples in a row and ends once the
 * path has been clear for aeb.clear_s; once it has stopped the vehicle in front of an obstacle it holds it while the obstacle stays within 1.5 margins.
 * No closing speed is measured: the front sensors' readings lagged the truck's own movement and jumped, which made that measure wrong both ways (the floor
 * and stand tests of 2026-12-12). The driver overrides a braking by pumping the throttle twice above where it was when the braking began (x to 1.3 x and back,
 * twice); it then stays off for the override time and comes back by itself. All quantities are full-size, as the vehicle sends them. Parameters come from
 * config/calibration_values.hpp, most of them guesses; the full deceleration and the reaction time were measured on the truck on 2026-12-12. */
#ifndef SDV_CORE_EMERGENCY_BRAKE_HPP
#define SDV_CORE_EMERGENCY_BRAKE_HPP
#include <array>
#include <cstdint>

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
    float throttleScale = 1.0F;    // the driver's throttle is multiplied by this (1: untouched, 0: none)
    bool throttleCut = false;      // throttleScale below 1
    bool unavailable = true;       // the function cannot see the path, and the driver is to be told
    bool warning = false;          // not braking yet, but about to: the driver is to be warned
};

/* The throttle that counts as the top of a pump, for a throttle of `held` percent when the braking began: pumped above it by the calibrated share (full throttle
 * at most), less the margin, and always clear of the margin around `held`, so that an unsteady trigger never counts. 0 if there is no override from there. */
std::uint8_t pumpTopPct(std::uint8_t held) noexcept;

/* The distance needed to stop from `speedMps` at the full deceleration. */
float stoppingDistanceM(float speedMps) noexcept;

/* The share of the full deceleration (0 and up; 1 or more: full, or too late) needed to stop from `speedMps` within `distanceM`, the margin left after the
 * reaction distance. */
float brakeShareNeeded(float speedMps, float distanceM) noexcept;

/* The distance at which `share` of the full deceleration is needed at `speedMps`: the curve for that speed. */
float distanceAtShareM(float speedMps, float share) noexcept;

/* The distance within which the driver is warned at `speedMps`: at aeb.warn_share, and at least aeb.warn_lead_s before the brake starts. */
float warningDistanceM(float speedMps) noexcept;

class EmergencyBrake {
public:
    BrakeOutput step(const BrakeInput& input) noexcept;

private:
    void watchOverride(const BrakeInput& input) noexcept;
    void watchWarning(const BrakeInput& input, float distance) noexcept;   // for a new sample
    void judge(const BrakeInput& input) noexcept;                          // for a new sample

    bool braking_ = false;          // brakePct_ above 0
    bool acting_ = false;           // easing and braking as the targets say
    float brakePct_ = 0.0F;         // the brake as it moves towards targetPct_
    float targetPct_ = 0.0F;
    float scale_ = 1.0F;            // the throttle's scale as it moves towards targetScale_
    float targetScale_ = 1.0F;
    bool urgent_ = false;           // the brake target is reached at once
    std::uint64_t lastMs_ = 0U;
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
