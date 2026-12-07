/* The remote's real controls on the ADS1115 (pin plan: docs/hardware/remote_pinout.md): steering, throttle and brake, and the gear lever. The trim potentiometer
 * goes in the demands too (byte 5 of the frame). Built in only in the `controls` environment; the bench one takes its demands from the console. */
#pragma once

#include <cstdint>

#include "ads1115.hpp"
#include "control_mapping.hpp"
#include "demands.hpp"

namespace sdv::remote {

class DriverControls {
public:
    /* False if the ADS1115 does not answer. */
    bool begin();

    /* From every pass of the main loop: reads on, and sets steering, throttle, brake and gear of `demands` from what has been read. */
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
};

}  // namespace sdv::remote
