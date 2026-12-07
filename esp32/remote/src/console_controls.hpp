/* The driver's controls as typed on the USB console, one command a line, in place of the joystick and the other controls. */
#pragma once

#include <cstdint>

#include "demands.hpp"

namespace sdv::remote {

/* What was asked of the board besides driving, by the lines read in one call. */
struct Requests {
    uint16_t inject = 0;    // call this test of the catalogue
    bool release = false;   // end the test in hand
    bool status = false;    // `?`: show more than the demands, if the board has more to show
};

/* Reads what has arrived on the console and changes `demands` for each complete line. */
void readControls(Demands& demands, Requests& requests);

}  // namespace sdv::remote
