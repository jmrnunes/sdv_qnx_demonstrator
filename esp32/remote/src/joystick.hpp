/* What the remote's joystick means (C++17, no Arduino calls, so the laptop test uses it): its two axes, read on the ESP32's own 12-bit converter (0 to 4095), into
 * momentary pushes, one per movement. The safety core keeps what a push switches (qnx/safety_core/body_controls.hpp).
 *
 * Measured on 2026-12-08, the stick pushed the way its owner chose for each function: at rest X is about 1925 and Y about 1855; pushed, an axis goes right to
 * its end, 0 or 4095. X high is the left blinker, X low the right blinker, Y high the low beam, Y low the high beam. The thresholds are chosen, not measured. */
#pragma once

#include <cstdint>

namespace sdv::remote {

constexpr int kJoyPushLow = 1000;     // an axis below this is pushed to its low end
constexpr int kJoyPushHigh = 2900;    // above this, to its high end
constexpr int kJoyBackLow = 1400;     // the stick counts as back at rest once both axes are between these two
constexpr int kJoyBackHigh = 2500;
constexpr uint32_t kJoyHoldMs = 40;   // a push counts once it has stayed in place this long (a glitch is shorter)

enum class JoyPush : uint8_t { None, LeftBlinker, RightBlinker, LowBeam, HighBeam };

class Joystick {
public:
    /* Called with each new reading; the answer is a push once per movement, after it has held for kJoyHoldMs, and None otherwise. A movement is over when the
       stick is back at rest; both axes pushed at once (a diagonal, or a disconnected stick) is no push. */
    JoyPush update(int x, int y, uint32_t nowMs);
    /* Where the stick is held now: a zone it has stayed in for kJoyHoldMs, None when it is at rest, between zones or has only just moved. Unlike the push, it lasts as long
       as the stick is held (the high beam's flash needs that). */
    JoyPush held() const { return held_; }

private:
    JoyPush zone_ = JoyPush::None;   // where the stick is pushed now
    uint32_t sinceMs_ = 0;           // since when it has been there
    bool spent_ = false;             // this movement has been given already: wait for the rest
    JoyPush held_ = JoyPush::None;   // see held()
};

}  // namespace sdv::remote
