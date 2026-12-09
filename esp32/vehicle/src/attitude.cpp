#include "attitude.hpp"

#include <cmath>

namespace sdv::vehicle {

namespace {

constexpr float kGravityMps2 = 9.81F;
constexpr float kGravityShare = 0.06F;      // of a new reading in the estimate of where gravity points, per reading (30 ms): about half a second
constexpr float kLongitudinalShare = 0.3F;  // of a new change of speed in the filtered one, per new speed (100 ms): about a third of a second
constexpr uint32_t kLongestSpeedStepMs = 500;   // a gap between speeds longer than this is not a derivative

}  // namespace

void Attitude::update(const std::array<float, 3>& accelG, float yawRateRadps, float speedMps, uint32_t speedAtMs)
{
    if (haveSpeed_ && (speedAtMs != lastSpeedAtMs_)) {
        const uint32_t stepMs = speedAtMs - lastSpeedAtMs_;
        if ((stepMs > 0U) && (stepMs <= kLongestSpeedStepMs)) {
            const float change = ((speedMps - lastSpeedMps_) / (static_cast<float>(stepMs) / 1000.0F)) / kGravityMps2;
            expectedLongG_ += kLongitudinalShare * (change - expectedLongG_);
        }
    }
    if (!haveSpeed_ || (speedAtMs != lastSpeedAtMs_)) {
        lastSpeedMps_ = speedMps;
        lastSpeedAtMs_ = speedAtMs;
        haveSpeed_ = true;
    }
    expectedLateralG_ = (speedMps * yawRateRadps) / kGravityMps2;   // the corner: toward the left for a left turn, whichever way the vehicle drives

    const std::array<float, 3> withoutMotion{accelG[0] - expectedLongG_, accelG[1] - expectedLateralG_, accelG[2]};
    for (size_t axis = 0; axis < 3; ++axis) {
        gravity_[axis] = haveGravity_ ? (gravity_[axis] + (kGravityShare * (withoutMotion[axis] - gravity_[axis]))) : withoutMotion[axis];
        dynamic_[axis] = accelG[axis] - gravity_[axis];
    }
    haveGravity_ = true;
}

float Attitude::rollRad() const
{
    return std::atan2(gravity_[1], gravity_[2]);
}

float Attitude::pitchRad() const
{
    return std::atan2(gravity_[0], std::sqrt((gravity_[1] * gravity_[1]) + (gravity_[2] * gravity_[2])));
}

}  // namespace sdv::vehicle
