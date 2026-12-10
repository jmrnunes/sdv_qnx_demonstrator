#include "outputs.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint8_t kRight = 0;
constexpr uint8_t kLeft = 1;
constexpr uint8_t kBrake = 2;
constexpr uint8_t kLowBeam = 3;                 // lit only when asked for: there is no presence light
constexpr uint16_t kTailLight = kPcaFull / 5;   // the rear light (the brake channel) while the low beam is on; braking is full
constexpr uint8_t kHighBeam = 4;
constexpr uint8_t kFog = 5;                     // front and rear fog lights on one channel; lit by the joystick press until the vehicle has a buzzer
constexpr uint8_t kReverse = 6;
constexpr uint8_t kRearServo = 14;   // next to the front one, where it is plugged in on the truck (Jorge, 2026-12-08)
constexpr uint8_t kFrontServo = 15;
constexpr uint32_t kBlinkHalfMs = 400;
constexpr int kServoMiddleMinUs = 1000;
constexpr int kServoMiddleMaxUs = 2000;
constexpr int kServoTravelMinUs = 100;
constexpr int kServoTravelMaxUs = 900;
constexpr float kRearServoSign = 1.0F;     // the core's rear angle is positive to the left: that needs the pulse the same way as a left at the front (checked on the truck, 2026-12-09)
constexpr float kFrontServoSign = -1.0F;   // the front servo is fitted so that a positive steering demand (right) needs the pulse the other way

int servoUs(float share, int travelUs, int middleUs)
{
    const float limited = (share > 1.0F) ? 1.0F : ((share < -1.0F) ? -1.0F : share);
    return middleUs + static_cast<int>(limited * static_cast<float>(travelUs));
}

}  // namespace

void Outputs::light(uint8_t channel, uint16_t counts)
{
    if ((written_[channel] != counts) && pca_.set(channel, counts)) {
        written_[channel] = counts;
    }
}

void Outputs::apply(const sdv::sim::DriveCommand& command, bool alone, char gear, uint32_t nowMs)
{
    const bool hazard = alone || ((command.flags & sdv::sim::kFlagHazard) != 0);
    const uint16_t blink = (hazard && (((nowMs / kBlinkHalfMs) % 2) == 0)) ? kPcaFull : 0;
    const uint8_t body = alone ? static_cast<uint8_t>(0) : command.body;
    const bool blinkLit = ((nowMs / kBlinkHalfMs) % 2) == 0;
    light(kRight, (hazard ? (blink != 0) : (blinkLit && ((body & sdv::sim::kBodyRightIndicator) != 0))) ? kPcaFull : 0);
    light(kLeft, (hazard ? (blink != 0) : (blinkLit && ((body & sdv::sim::kBodyLeftIndicator) != 0))) ? kPcaFull : 0);
    light(kLowBeam, ((command.body & sdv::sim::kBodyLowBeam) != 0) ? kPcaFull : 0);   // lit only when asked for; kept when alone, as the core keeps it
    light(kHighBeam, ((body & sdv::sim::kBodyHighBeam) != 0) ? kPcaFull : 0);
    light(kFog, ((body & sdv::sim::kBodyHorn) != 0) ? kPcaFull : 0);   // the horn's bit: no buzzer yet, so the fog lights stand in for it
    const bool lowBeamOn = (command.body & sdv::sim::kBodyLowBeam) != 0;
    light(kBrake, (alone || (command.brakePct > 0)) ? kPcaFull : (lowBeamOn ? kTailLight : 0));
    light(kReverse, (gear == 'R') ? kPcaFull : 0);
    if (!servos_) {
        return;
    }
    const float front = alone ? 0.0F : (kFrontServoSign * static_cast<float>(command.steeringPct) / 100.0F);
    const float rear = alone ? 0.0F : kRearServoSign * sdv::sim::steeringShare(static_cast<float>(command.rearAngleDeciDeg) / 10.0F);   // the rear has the front's linkage: its curve
    pca_.pulse(kFrontServo, static_cast<uint16_t>(servoUs(front, frontTravelUs_, frontMiddleUs_)));
    pca_.pulse(kRearServo, static_cast<uint16_t>(servoUs(rear, rearTravelUs_, rearMiddleUs_)));
}

void Outputs::setServoTravel(int frontUs, int rearUs)
{
    frontTravelUs_ = (frontUs < kServoTravelMinUs) ? kServoTravelMinUs : ((frontUs > kServoTravelMaxUs) ? kServoTravelMaxUs : frontUs);
    rearTravelUs_ = (rearUs < kServoTravelMinUs) ? kServoTravelMinUs : ((rearUs > kServoTravelMaxUs) ? kServoTravelMaxUs : rearUs);
}

void Outputs::setServoMiddle(int frontUs, int rearUs)
{
    frontMiddleUs_ = (frontUs < kServoMiddleMinUs) ? kServoMiddleMinUs : ((frontUs > kServoMiddleMaxUs) ? kServoMiddleMaxUs : frontUs);
    rearMiddleUs_ = (rearUs < kServoMiddleMinUs) ? kServoMiddleMinUs : ((rearUs > kServoMiddleMaxUs) ? kServoMiddleMaxUs : rearUs);
}

void Outputs::servos(bool on)
{
    servos_ = on;
    if (!on) {
        pca_.set(kFrontServo, 0);
        pca_.set(kRearServo, 0);
    }
}

}  // namespace sdv::vehicle
