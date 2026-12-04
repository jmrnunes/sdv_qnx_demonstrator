/* The two front ultrasonic corners, read in turn by a task of their own, since a reading waits up to 30 ms for its echo and the radio loop must not. */
#pragma once

#include <cstdint>

namespace sdv::vehicle {

struct FrontRanges {
    uint32_t leftMm = 0;    // as the sensors see it, at the model's size; 0: no echo within range
    uint32_t rightMm = 0;
    bool current = false;   // both were read within the last half second
};

/* Starts the task; call after startRangers(). False if it cannot be made. */
bool startRangerTask();
FrontRanges frontRanges(uint32_t nowMs);

}  // namespace sdv::vehicle
