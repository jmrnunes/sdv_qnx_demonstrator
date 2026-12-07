/* The remote's RGB LED (docs/hardware/remote_pinout.md: GPIO 19 red, 18 green, 23 blue, common cathode): the state of the link as heard (link_watch.hpp),
 * red, yellow or green (status_led_color.hpp). Every channel is kept to a quarter of its full duty: the LED is bright at that, and the pins stay well inside
 * what they may drive. */
#pragma once

#include <cstdint>

#include "link_watch.hpp"

namespace sdv::remote {

class StatusLed {
public:
    static constexpr uint8_t kMaxDuty = 64;       // a quarter of 255

    /* Sets up the three PWM channels, all dark. */
    void begin();

    /* Shows the state of the link. */
    void show(LinkState state);
};

}  // namespace sdv::remote
