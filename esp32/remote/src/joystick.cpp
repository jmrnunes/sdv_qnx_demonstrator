/* See joystick.hpp. */
#include "joystick.hpp"

namespace sdv::remote {

namespace {

/* Where the stick is pushed: one axis out and the other not. */
JoyPush zoneOf(int x, int y)
{
    const bool xHigh = x > kJoyPushHigh;
    const bool xLow = x < kJoyPushLow;
    const bool yHigh = y > kJoyPushHigh;
    const bool yLow = y < kJoyPushLow;
    const bool xOut = xHigh || xLow;
    const bool yOut = yHigh || yLow;
    if (xOut == yOut) {
        return JoyPush::None;   // at rest, or both out
    }
    if (xOut) {
        return xHigh ? JoyPush::LeftBlinker : JoyPush::RightBlinker;
    }
    return yHigh ? JoyPush::LowBeam : JoyPush::HighBeam;
}

bool atRest(int x, int y)
{
    return (x > kJoyBackLow) && (x < kJoyBackHigh) && (y > kJoyBackLow) && (y < kJoyBackHigh);
}

}  // namespace

JoyPush Joystick::update(int x, int y, uint32_t nowMs)
{
    if (atRest(x, y)) {
        spent_ = false;
    }
    const JoyPush zone = zoneOf(x, y);
    if (zone != zone_) {
        zone_ = zone;
        sinceMs_ = nowMs;
        held_ = JoyPush::None;
        return JoyPush::None;
    }
    held_ = ((zone == JoyPush::None) || ((nowMs - sinceMs_) < kJoyHoldMs)) ? JoyPush::None : zone;
    if ((zone == JoyPush::None) || spent_ || ((nowMs - sinceMs_) < kJoyHoldMs)) {
        return JoyPush::None;
    }
    spent_ = true;
    return zone;
}

}  // namespace sdv::remote
