/* See body_controls.hpp. */
#include "body_controls.hpp"

namespace sdv::core {

void BodyControls::apply(const Region& region, uint64_t nowMs, DriveCommand& command) noexcept
{
    if (screenHazard_) {
        command.flags = static_cast<uint8_t>(command.flags | kFlagHazard);   // the screen's button, with the remote's switch and the safe state
    }
    RemoteDemands remote;
    uint64_t atMs = 0U;
    const bool current = readConsistent(region.remote, remote, atMs) && (nowMs >= atMs) && ((nowMs - atMs) <= kStaleAfterMs);
    if (!current) {
        heard_ = false;
        body_ = static_cast<uint8_t>(body_ & kBodyLowBeam);
        highLatched_ = false;
        command.body = body_;
        return;
    }
    const uint8_t pushed = heard_ ? static_cast<uint8_t>(remote.buttons & static_cast<uint8_t>(~buttons_)) : static_cast<uint8_t>(0U);
    heard_ = true;
    buttons_ = remote.buttons;
    if ((pushed & kButtonJoyUp) != 0U) {
        body_ = static_cast<uint8_t>((body_ ^ kBodyLeftIndicator) & static_cast<uint8_t>(~kBodyRightIndicator));
    }
    if ((pushed & kButtonJoyDown) != 0U) {
        body_ = static_cast<uint8_t>((body_ ^ kBodyRightIndicator) & static_cast<uint8_t>(~kBodyLeftIndicator));
    }
    if ((pushed & kButtonJoyForward) != 0U) {
        body_ = static_cast<uint8_t>(body_ ^ kBodyLowBeam);
    }
    const bool lowBeamOn = (body_ & kBodyLowBeam) != 0U;
    if (!lowBeamOn) {
        highLatched_ = false;
    } else if ((pushed & kButtonJoyBack) != 0U) {
        highLatched_ = !highLatched_;
    }
    const bool highBeamOn = lowBeamOn ? highLatched_ : ((remote.buttons & kButtonJoyBack) != 0U);   // low beam off: only while the stick is held back
    body_ = static_cast<uint8_t>((body_ & static_cast<uint8_t>(~kBodyHighBeam)) | (highBeamOn ? kBodyHighBeam : 0U));
    body_ = static_cast<uint8_t>(body_ & static_cast<uint8_t>(~kBodyHorn));
    if ((remote.buttons & kButtonHorn) != 0U) {
        body_ = static_cast<uint8_t>(body_ | kBodyHorn);
    }
    command.body = body_;
}

uint8_t commandedLights(const DriveCommand& command) noexcept
{
    constexpr uint8_t kBeamsAndIndicators = kBodyLeftIndicator | kBodyRightIndicator | kBodyLowBeam | kBodyHighBeam;   // the same bits in both layouts
    constexpr uint8_t kBrakeLamp = 0x10U;
    constexpr uint8_t kHazard = 0x20U;
    uint8_t lights = static_cast<uint8_t>(command.body & kBeamsAndIndicators);
    if (command.brakePct > 0U) {
        lights = static_cast<uint8_t>(lights | kBrakeLamp);
    }
    if ((command.flags & kFlagHazard) != 0U) {
        lights = static_cast<uint8_t>(lights | kHazard);
    }
    return lights;
}

}  // namespace sdv::core
