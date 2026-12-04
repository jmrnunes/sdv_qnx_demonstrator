/* The small display, only far enough to see that it works: no picture is drawn yet. */
#pragma once

#include <Wire.h>

namespace sdv::vehicle {

/* Every pixel lit, or the display dark. False if it does not answer. */
bool lightDisplay(TwoWire& bus, bool on);

}  // namespace sdv::vehicle
