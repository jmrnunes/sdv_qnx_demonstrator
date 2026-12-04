/* Automatic emergency braking (docs/architecture/emergency_braking.md; C++17, no operating system, no heap). It brakes fully when the distance to an obstacle in
 * the direction of travel is no longer enough to stop: reaction distance, braking distance and a margin. The brake stays until the path has been clear for a
 * while, or the driver overrides it: during the braking, pumping the throttle twice above where it was when the braking began (x to 1.3 x and back, twice).
 * It then stays off for the override time and comes back by itself. Before it brakes it says that it is about to: the obstacle is within a calibrated multiple of the
 * distance at which the brake starts, or closer than a calibrated time before that distance, whichever is farther (docs/architecture/driver_warnings.md; the
 * override silences the warning too). All quantities are full-size, as the vehicle sends them.
 * Parameters come from config/calibration_values.hpp, most of them still guesses. */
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
    bool braking = false;       // brake fully, no throttle
    bool unavailable = true;    // the function cannot see the path, and the driver is to be told
    bool warning = false;       // not braking yet, but about to: the driver is to be warned
};

/* The throttle that counts as the top of a pump, for a throttle of `held` percent when the braking began: pumped above it by the calibrated share (full throttle
 * at most), less the margin, and always clear of the margin around `held`, so that an unsteady trigger never counts. 0 if there is no override from there. */
std::uint8_t pumpTopPct(std::uint8_t held) noexcept;

/* The distance needed to stop from `speedMps`. */
float stoppingDistanceM(float speedMps) noexcept;

/* The distance within which an obstacle is warned of at `speedMps`. */
float warningDistanceM(float speedMps) noexcept;

class EmergencyBrake {
public:
    BrakeOutput step(const BrakeInput& input) noexcept;

private:
    void watchOverride(const BrakeInput& input) noexcept;
    void watchWarning(const BrakeInput& input, float distance) noexcept;   // for a new sample

    bool braking_ = false;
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
