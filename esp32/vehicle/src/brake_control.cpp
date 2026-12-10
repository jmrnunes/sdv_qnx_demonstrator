#include "brake_control.hpp"

#include <cmath>

namespace sdv::vehicle {

float BrakeControl::step(const BrakeInput& in)
{
    if ((in.brakePct == 0) || ((in.gear != 'D') && (in.gear != 'R'))) {
        dutyPct_ = 0.0F;
        return 0.0F;   // P and N: the motor coasts whatever the brake
    }
    const bool moving = std::fabs(in.speedMps) >= kStopMps;
    const float brake = (in.brakePct > 100) ? 1.0F : (static_cast<float>(in.brakePct) / 100.0F);
    const float target = moving ? (brake * kThrustMaxPct) : 0.0F;
    const float step = kThrustRampPctPerS * (static_cast<float>(kTickMs) / 1000.0F);
    const float delta = target - dutyPct_;
    dutyPct_ = (delta > step) ? (dutyPct_ + step) : ((delta < -step) ? (dutyPct_ - step) : target);
    return dutyPct_;
}

}  // namespace sdv::vehicle
