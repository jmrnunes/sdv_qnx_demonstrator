/* The motion sensor's readings as the vehicle sends them (docs/architecture/calibration.md): full-size, gravity removed. Gravity is taken as what stays in the readings
 * (a slow estimate, with the corner and the change of speed taken out first: attitude.hpp) and removed BEFORE the scale, so that a tilt is not multiplied; what is left is
 * multiplied by the model's length scale. Rates are in rad/s, unchanged
 * by the scale. Sensor x is taken as forward, y as left, z as up (checked on the truck by tilting it onto its left side, 2026-12-09). Roll is positive with the right side
 * down and pitch positive nose up, as drawn today. */
#pragma once

#include <Wire.h>

#include <array>

#include "attitude.hpp"
#include "sensors.hpp"
#include "sim_signals.hpp"

namespace sdv::vehicle {

class MotionMeasure {
public:
    /* Reads the sensor and fills `out` (accelerations, rates, roll and pitch; the front steering angle is the caller's). `speedMps` is the model's speed, positive forward,
     * measured at `speedAtMs`. False if the sensor did not answer. */
    bool update(TwoWire& bus, float speedMps, uint32_t speedAtMs, sdv::sim::Motion& out);
    /* The last reading as the sensor gave it, in g and degrees a second, and the gravity taken from it. */
    const Motion& raw() const { return raw_; }
    const Attitude& attitude() const { return attitude_; }

private:
    Motion raw_{};
    Attitude attitude_;
};

}  // namespace sdv::vehicle
