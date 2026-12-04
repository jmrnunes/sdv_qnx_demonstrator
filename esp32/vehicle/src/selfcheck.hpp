/* What of the vehicle board can be judged without a person looking or listening: the devices on bus 0 answer as they should, the motion sensor reads steadily,
 * and what each ultrasonic corner reports over a few seconds. */
#pragma once

#include <Wire.h>

#include "pca9685.hpp"

namespace sdv::vehicle {

/* Prints one line per item. Uses the spare PWM channel 12 only, so that no light or servo moves. */
void selfCheck(TwoWire& bus0, Pca9685& pca);

}  // namespace sdv::vehicle
