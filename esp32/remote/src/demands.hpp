/* What the driver asks for. Whatever reads it fills this; today the console does (console_controls), later the remote's joystick and controls will. */
#pragma once

#include <cstdint>

namespace sdv::remote {

struct Demands {
    uint8_t throttlePct = 0;
    uint8_t brakePct = 0;
    int8_t steeringPct = 0;   // -100 full left to +100 full right
    int8_t trimPct = 0;       // the steering trim, -100 to +100 of its travel, right positive; the safety core decides what it is worth
    char gear = 'P';          // 'P' 'R' 'N' 'D'
    bool hazard = false;
    bool horn = false;
    bool rally = false;
    uint8_t joystick = 0;      // the push not yet sent as long as one lasts: a sim::kButtonJoy bit
    uint32_t joystickAtMs = 0; // when it was made
    uint8_t joystickHeld = 0;  // the sim::kButtonJoy bit of a push held for as long as the stick is held: back, for the high beam's flash
};

}  // namespace sdv::remote
