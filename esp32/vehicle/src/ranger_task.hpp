/* The four ultrasonic corners, read in turn by a task of their own, one every 25 ms (so each every 100 ms), since a reading waits up to 20 ms for its echo and the radio loop
 * must not. Corner order as in sensors.hpp: front left, front right, rear left, rear right. */
#pragma once

#include <array>
#include <cstdint>

namespace sdv::vehicle {

struct FrontRanges {
    uint32_t leftMm = 0;    // as the sensors see it, at the model's size; 0: no echo within range
    uint32_t rightMm = 0;
    bool current = false;   // both were read within the last half second
};

struct AllRanges {
    std::array<uint32_t, 4> mm{};   // as the sensors see it, at the model's size; 0: no echo within range
    bool current = false;           // all four were read within the last half second
};

/* Starts the task; call after startRangers(). False if it cannot be made. */
bool startRangerTask();
FrontRanges frontRanges(uint32_t nowMs);
AllRanges allRanges(uint32_t nowMs);

}  // namespace sdv::vehicle
