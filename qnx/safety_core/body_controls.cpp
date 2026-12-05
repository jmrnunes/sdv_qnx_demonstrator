/* See body_controls.hpp. */
#include "body_controls.hpp"

namespace sdv::core {

void BodyControls::apply(const Region& region, uint64_t nowMs, DriveCommand& command) noexcept
{
    RemoteDemands remote;
    uint64_t atMs = 0U;
    const bool current = readConsistent(region.remote, remote, atMs) && (nowMs >= atMs) && ((nowMs - atMs) <= kStaleAfterMs);
    if (!current) {
        heard_ = false;
        body_ = static_cast<uint8_t>(body_ & kBodyLowBeam);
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
    if ((pushed & kButtonJoyBack) != 0U) {
        body_ = static_cast<uint8_t>(body_ ^ kBodyHighBeam);
    }
    body_ = static_cast<uint8_t>(body_ & static_cast<uint8_t>(~kBodyHorn));
    if ((remote.buttons & kButtonHorn) != 0U) {
        body_ = static_cast<uint8_t>(body_ | kBodyHorn);
    }
    command.body = body_;
}

}  // namespace sdv::core
