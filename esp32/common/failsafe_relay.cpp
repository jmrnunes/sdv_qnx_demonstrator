#include "failsafe_relay.hpp"

#include <cmath>

namespace sdv::esp32 {

namespace sim = sdv::sim;

namespace {

constexpr float kDeciDegPerRad = 572.957795F;   // 10 * 180 / pi

int clampPct(int value, int low)
{
    return (value < low) ? low : ((value > 100) ? 100 : value);
}

}  // namespace

bool FailsafeRelay::relay(const sdv::link::Frame& remote, sim::DriveCommand& command)
{
    if ((remote.unit != sim::kUnitRemote) || (remote.type != sim::kTypeRemoteDemands) || (remote.length != sim::kRemoteDemandsLength)) {
        return false;
    }
    const int throttle = clampPct(remote.payload[0], 0);
    const int brake = clampPct(remote.payload[1], 0);
    const int driver = clampPct(static_cast<int8_t>(remote.payload[2]), -100);
    const uint8_t gear = remote.payload[3];
    const uint8_t buttons = remote.payload[4];
    const int trim = clampPct(static_cast<int8_t>(remote.payload[5]), -100);

    sim::DriveCommand out;
    out.brakePct = static_cast<uint8_t>(brake);
    out.throttlePct = (brake > 0) ? static_cast<uint8_t>(0) : static_cast<uint8_t>(throttle);
    out.steeringPct = static_cast<int8_t>(clampPct(driver + ((trim * kTrimAuthorityPct) / 100), -100));
    out.gear = gear;
    out.flags = ((buttons & sim::kButtonHazard) != 0) ? sim::kFlagHazard : static_cast<uint8_t>(0);
    /* The rear: the front's angle for the driver's steering (without the trim, which corrects the front only), mirrored, so both wheels move as a set the opposite way. */
    out.rearAngleDeciDeg = static_cast<int16_t>(std::lround(-sim::frontRadians(static_cast<int8_t>(driver)) * kDeciDegPerRad));
    out.assistState = 0;
    out.body = body(buttons);
    out.errorCode = sim::kErrorCoreOut;
    command = out;
    return true;
}

/* The core's body controls (qnx/safety_core/body_controls.cpp), on the remote's buttons byte. */
uint8_t FailsafeRelay::body(uint8_t buttons)
{
    const uint8_t pushed = heard_ ? static_cast<uint8_t>(buttons & static_cast<uint8_t>(~buttons_)) : static_cast<uint8_t>(0);
    heard_ = true;
    buttons_ = buttons;
    if ((pushed & sim::kButtonJoyUp) != 0) {
        body_ = static_cast<uint8_t>((body_ ^ sim::kBodyLeftIndicator) & static_cast<uint8_t>(~sim::kBodyRightIndicator));
    }
    if ((pushed & sim::kButtonJoyDown) != 0) {
        body_ = static_cast<uint8_t>((body_ ^ sim::kBodyRightIndicator) & static_cast<uint8_t>(~sim::kBodyLeftIndicator));
    }
    if ((pushed & sim::kButtonJoyForward) != 0) {
        body_ = static_cast<uint8_t>(body_ ^ sim::kBodyLowBeam);
    }
    const bool lowBeamOn = (body_ & sim::kBodyLowBeam) != 0;
    if (!lowBeamOn) {
        highLatched_ = false;
    } else if ((pushed & sim::kButtonJoyBack) != 0) {
        highLatched_ = !highLatched_;
    }
    const bool highBeamOn = lowBeamOn ? highLatched_ : ((buttons & sim::kButtonJoyBack) != 0);   // low beam off: a flash, only while held back
    body_ = static_cast<uint8_t>((body_ & static_cast<uint8_t>(~sim::kBodyHighBeam)) | (highBeamOn ? sim::kBodyHighBeam : 0));
    body_ = static_cast<uint8_t>(body_ & static_cast<uint8_t>(~sim::kBodyHorn));
    if ((buttons & sim::kButtonHorn) != 0) {
        body_ = static_cast<uint8_t>(body_ | sim::kBodyHorn);
    }
    return body_;
}

}  // namespace sdv::esp32
