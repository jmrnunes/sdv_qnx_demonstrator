/* Rear-steering stability control (docs/architecture/stability_control.md; C++17, no operating system, no heap). It compares the acceleration and yaw rate the
 * vehicle should have, from its speed and the front steering command (kinematic bicycle model, no tyre slip), with what its motion sensor reports, and corrects
 * oversteer with the rear wheels and understeer with a brake request. The front angle is the one the vehicle reports it has applied (it converts the steering
 * wheel's demand with its own calibration); the rear angle is the one the core sent, as nothing measures it.
 *
 * The rear wheels also steer for the infotainment's rear-steering mode (rear_steer.hpp, docs/architecture/rear_steering.md): that angle comes in as
 * requestedRearDeciDeg and is sent while this control does not correct. While it corrects, and until its own angle has come back to the centre, its angle
 * overrides the request.
 *
 * Whether the yaw rate is wrong is judged against what the vehicle should do with the wheels as they are, its own rear correction included, so that the
 * correction's effect is not taken for a new fault. The acceleration, and how much to correct, are judged against what the driver asks for. A correction keeps the side it began on
 * until it has ended, so it cannot swing from one side to the other.
 *
 * All quantities are full-size, as the vehicle sends them: no scaling here. The accelerations arrive with gravity already removed. Axes: x forward, y left,
 * z up; angles and yaw rate positive to the left. Parameters come from config/calibration_values.hpp, most of them still guesses. */
#ifndef SDV_CORE_STABILITY_HPP
#define SDV_CORE_STABILITY_HPP
#include <array>
#include <cstddef>
#include <cstdint>

namespace sdv::core {

enum class StabilityState : std::uint8_t {
    Normal = 0U,
    LowSpeed = 1U,      // below the speed at which it acts, or reversing
    Oversteer = 2U,     // corrected with the rear wheels
    Understeer = 3U,    // a brake request
    Implausible = 4U,   // speed and motion sensor contradict each other (a locked or spinning wheel): not trusted
    SensorFault = 5U,   // data missing, old, frozen or out of range
    Oscillating = 6U    // its own output swung to and fro: switched off for a while
};

/* The newest speed and motion data the core holds, with when each arrived (the host's clock) and the sender's own counter and time, which say whether a sample
 * is new and how far apart two samples were taken. */
struct StabilityInput {
    std::uint64_t nowMs = 0U;
    bool speedValid = false;
    float speedMps = 0.0F;
    std::uint64_t speedAtMs = 0U;
    std::uint32_t speedCounter = 0U;
    std::uint32_t speedTimeMs = 0U;
    bool reversing = false;
    bool motionValid = false;
    float axMps2 = 0.0F;
    float ayMps2 = 0.0F;
    float azMps2 = 0.0F;
    float rollRateRadps = 0.0F;
    float pitchRateRadps = 0.0F;
    float yawRateRadps = 0.0F;
    std::uint64_t motionAtMs = 0U;
    std::uint32_t motionCounter = 0U;
    std::uint32_t motionTimeMs = 0U;
    float frontAngleRad = 0.0F;      // as the vehicle reports it, with the motion data; positive to the left
    bool rally = false;              // tolerate a steady slide
    std::int16_t requestedRearDeciDeg = 0;   // the rear angle the rear-steering mode asks for (0.1 degree, positive left): sent unless this control overrides it
};

struct StabilityOutput {
    StabilityState state = StabilityState::SensorFault;
    float rearAngleRad = 0.0F;       // the rear angle to send, this control's or the one requested; positive to the left
    std::int16_t rearAngleDeciDeg = 0;   // as in the command: 0.1 degree, positive left
    std::uint8_t brakePct = 0U;
    bool unavailable = true;         // the assist cannot act, and the driver is to be told
};

class Stability {
public:
    /* One control cycle. Call regularly with the host's monotonic clock in the input. */
    StabilityOutput step(const StabilityInput& input) noexcept;

private:
    static constexpr std::size_t kReversals = 50U;    // at least the largest calibratable number

    /* The errors between what should happen and what is measured, for this cycle. */
    struct Errors {
        float ratio = 1.0F;        // measured over expected acceleration
        float angleRad = 0.0F;     // direction of the measured acceleration against the expected one
        float yawRadps = 0.0F;     // yaw rate against the driver's grip-limited reference
        float disturbanceRadps = 0.0F;   // against what the wheels as they are, the rear included, should give
        float slipRadps = 0.0F;    // growth of the sideslip angle
        float referenceRadps = 0.0F;
        bool vectors = false;      // the expected acceleration is large enough for ratio and angle
    };

    void takeSpeed(const StabilityInput& input) noexcept;
    void takeMotion(const StabilityInput& input) noexcept;
    bool sensorFault(const StabilityInput& input) const noexcept;
    void followSteering(const StabilityInput& input, float dtS) noexcept;
    Errors errors(float speedMps, float dtS) noexcept;
    StabilityState classify(const StabilityInput& input, const Errors& error) noexcept;
    float correction(const Errors& error, float dtS) noexcept;
    bool oscillating(std::uint64_t nowMs) noexcept;

    bool started_ = false;
    std::uint64_t lastStepMs_ = 0U;

    bool haveSpeed_ = false;
    std::uint32_t speedCounter_ = 0U;
    std::uint32_t speedTimeMs_ = 0U;
    float speedMps_ = 0.0F;
    float axExpected_ = 0.0F;   // dv/dt, filtered like the measured accelerations

    bool haveMotion_ = false;
    std::uint32_t motionCounter_ = 0U;
    std::uint32_t motionTimeMs_ = 0U;
    std::array<float, 6U> lastRaw_{};
    std::uint32_t sameSamples_ = 0U;
    float ax_ = 0.0F;
    float ay_ = 0.0F;
    float yaw_ = 0.0F;

    float sentRearRad_ = 0.0F;   // the rear angle sent at the last step: this control's, or the one requested
    float frontRad_ = 0.0F;      // the wheels as they are expected to be: the front as reported, the rear as sent, after the steering's response
    float rearSeenRad_ = 0.0F;
    float driverYaw_ = 0.0F;     // expected from the front wheels alone, filtered like the measurement
    float wheelsYaw_ = 0.0F;     // expected from front and rear
    float ayExpected_ = 0.0F;
    int side_ = 0;               // of the correction under way: 1 rear to the left, -1 to the right

    std::uint64_t faultUntilMs_ = 0U;
    std::uint64_t lockUntilMs_ = 0U;
    bool spinning_ = false;
    float spinOnsetMps_ = 0.0F;
    std::uint64_t spinUntilMs_ = 0U;

    StabilityState state_ = StabilityState::Normal;
    float overHeldS_ = 0.0F;
    float underHeldS_ = 0.0F;
    float calmHeldS_ = 0.0F;
    float integral_ = 0.0F;
    float rearRad_ = 0.0F;       // this control's own rear angle: 0 when it does not correct and has come back

    int rearSign_ = 0;
    std::array<std::uint64_t, kReversals> reversals_{};
    std::size_t reversalCount_ = 0U;
    std::uint64_t disabledUntilMs_ = 0U;
};

}  // namespace sdv::core
#endif
