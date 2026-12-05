/* What the driver asks for. Whatever reads it fills this; today the console does (console_controls), later the remote's joystick and controls will. */
#pragma once

#include <cstdint>

namespace sdv::remote {

struct Demands {
    uint8_t throttlePct = 0;
    uint8_t brakePct = 0;
    int8_t steeringPct = 0;   // -100 full left to +100 full right
    char gear = 'P';          // 'P' 'R' 'N' 'D'
    bool hazard = false;
    bool horn = false;
    bool rally = false;
    uint8_t joystick = 0;      // the push not yet sent as long as one lasts: a sim::kButtonJoy bit
    uint32_t joystickAtMs = 0; // when it was made
};

}  // namespace sdv::remote
