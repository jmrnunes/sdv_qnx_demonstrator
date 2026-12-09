/* The remote's real controls (pin plan: docs/hardware/remote_pinout.md): steering, throttle and brake, and the gear lever on the ADS1115, with the trim
 * potentiometer (byte 5 of the frame), and the joystick and its press on the ESP32's own pins. Built in only in the `controls` environment; the bench one takes
 * its demands from the console. */
#pragma once

#include <cstdint>

#include "ads1115.hpp"
#include "control_mapping.hpp"
#include "demands.hpp"
#include "joystick.hpp"

namespace sdv::remote {

class DriverControls {
public:
    /* False if the ADS1115 does not answer. */
    bool begin();

    /* From every pass of the main loop: reads on, and sets steering, throttle, brake, gear and horn of `demands` from what has been read, and adds a push of the
       joystick when there is one. */
    void step(uint32_t nowMs, Demands& demands);

    /* One line: each input's average and what it means. */
    void print(uint32_t nowMs) const;

private:
    static constexpr uint32_t kStaleMs = 250;   // no new reading of an input for this long: the control is treated as not read

    bool fresh(uint8_t channel, uint32_t nowMs) const;

    Ads1115 adc_;
    Average average_[4];
    uint32_t readAtMs_[4] = {0, 0, 0, 0};
    GearSelector gear_;
    Joystick joystick_;
    uint32_t pushes_ = 0;          // pushes of the joystick given since start, for the status line
    uint8_t lastPush_ = 0;         // the last one, as the frame's bit
};

}  // namespace sdv::remote
