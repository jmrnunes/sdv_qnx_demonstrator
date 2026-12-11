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
    /* How far either side of the middle (microseconds of pulse) a full steering demand moves each servo; the middle is 1500. Kept inside 100 to 900. */
    void setServoTravel(int frontUs, int rearUs);
    /* The pulse (microseconds) at which each servo's wheels point straight; 1500 until it is measured. Kept inside 1000 to 2000. */
    void setServoMiddle(int frontUs, int rearUs);
    int frontMiddleUs() const { return frontMiddleUs_; }
    int rearMiddleUs() const { return rearMiddleUs_; }
    int frontTravelUs() const { return frontTravelUs_; }
    int rearTravelUs() const { return rearTravelUs_; }

private:
    void light(uint8_t channel, uint16_t counts);

    Pca9685& pca_;
    uint16_t written_[kPcaChannels] = {};
    bool servos_ = false;
    int frontMiddleUs_ = 1645;   // where the front wheels run straight on the ground: 183 steady straight samples at 4 % left of 1625 (2026-12-09)
    int rearMiddleUs_ = 1625;
    int frontTravelUs_ = 500;    // either side of the middle, for finer steering; checked on the truck by driving, the end stops of the linkage are not measured
    int rearTravelUs_ = 500;
};

}  // namespace sdv::vehicle
