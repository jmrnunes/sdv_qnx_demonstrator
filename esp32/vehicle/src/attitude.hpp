/* The vehicle's attitude and what is left of its acceleration (C++17, no Arduino calls, so the laptop test uses it). The accelerometer reads gravity plus what the vehicle is
 * doing. Gravity is the slow part, so it is estimated by a slow filter; but a long corner or a long push would be taken for a tilt. So what the vehicle is known to be doing
 * is taken out before the filter: sideways, speed times yaw rate (the corner), and along the vehicle, the change of the speed. Axes: x forward, y left, z up; yaw rate positive
 * to the left; the speed is positive forward. Everything is in the model's own units here; the scale to full size is applied afterwards (docs/architecture/calibration.md). */
#pragma once

#include <array>
#include <cstdint>

namespace sdv::vehicle {

class Attitude {
public:
    /* One reading: `accelG` as the sensor gives it, the yaw rate in rad/s, the speed in m/s as last measured and the time (ms) that speed was measured. Call at the sensor's rate. */
    void update(const std::array<float, 3>& accelG, float yawRateRadps, float speedMps, uint32_t speedAtMs);

    /* Where gravity points, in g, as the sensor's axes see it. */
    const std::array<float, 3>& gravityG() const { return gravity_; }
    /* What is left of the reading: the vehicle's own acceleration, in g. */
    const std::array<float, 3>& dynamicG() const { return dynamic_; }
    /* What the correction took out (the corner and the change of speed), in g. */
    float expectedLateralG() const { return expectedLateralG_; }
    float expectedLongitudinalG() const { return expectedLongG_; }
    /* Roll (right side down positive) and pitch (nose up positive), in radians, from where gravity points. */
    float rollRad() const;
    float pitchRad() const;

private:
    std::array<float, 3> gravity_{};
    std::array<float, 3> dynamic_{};
    float expectedLateralG_ = 0.0F;
    float expectedLongG_ = 0.0F;
    float lastSpeedMps_ = 0.0F;
    uint32_t lastSpeedAtMs_ = 0;
    bool haveSpeed_ = false;
    bool haveGravity_ = false;
};

}  // namespace sdv::vehicle
