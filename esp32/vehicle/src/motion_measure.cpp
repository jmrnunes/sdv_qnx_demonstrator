#include "motion_measure.hpp"

#include "calibration_values.hpp"

namespace sdv::vehicle {

namespace {

constexpr float kGravityMps2 = 9.81F;
constexpr float kRadPerDegree = 0.01745329F;
/* What turns an acceleration of the model into the full-size vehicle's. Following calibration.md: the length scale, as the speed and the distances. */
constexpr float kAccelerationScale = sdv::calibration::kModelLengthScale;

}  // namespace

bool MotionMeasure::update(TwoWire& bus, float speedMps, uint32_t speedAtMs, sdv::sim::Motion& out)
{
    if (!readMotion(bus, raw_)) {
        return false;
    }
    const float yawRateRadps = raw_.rateDegPerS[2] * kRadPerDegree;
    attitude_.update(raw_.accelG, yawRateRadps, speedMps, speedAtMs);
    const float toMps2 = kGravityMps2 * kAccelerationScale;
    out.axMps2 = attitude_.dynamicG()[0] * toMps2;
    out.ayMps2 = attitude_.dynamicG()[1] * toMps2;
    out.azMps2 = attitude_.dynamicG()[2] * toMps2;
    out.rollRateRadps = raw_.rateDegPerS[0] * kRadPerDegree;
    out.pitchRateRadps = raw_.rateDegPerS[1] * kRadPerDegree;
    out.yawRateRadps = yawRateRadps;
    out.rollRad = attitude_.rollRad();
    out.pitchRad = attitude_.pitchRad();
    return true;
}

}  // namespace sdv::vehicle
