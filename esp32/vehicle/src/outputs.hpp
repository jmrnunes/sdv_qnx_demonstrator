/* What the vehicle board does with the safety core's command: the lights on the PWM module and, if switched on, the two steering servos. The servos' middle,
 * travel and directions are not calibrated, so they stay without pulses until asked for. */
#pragma once

#include <cstdint>

#include "pca9685.hpp"
#include "sim_signals.hpp"

namespace sdv::vehicle {

class Outputs {
public:
    explicit Outputs(Pca9685& pca) : pca_(pca) {}

    /* `command` is the core's last one; `alone` is true when none has arrived lately and the vehicle is on its own: hazard lights, motor off. */
    void apply(const sdv::sim::DriveCommand& command, bool alone, char gear, uint32_t nowMs);
    void servos(bool on);
    bool servosOn() const { return servos_; }

private:
    void light(uint8_t channel, uint16_t counts);

    Pca9685& pca_;
    uint16_t written_[kPcaChannels] = {};
    bool servos_ = false;
};

}  // namespace sdv::vehicle
