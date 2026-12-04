/* How a running test makes a vehicle's values wrong (injection/catalogue.hpp; C++17, no operating system, no heap). Shared by whatever stands for the vehicle: the
 * simulated one of sim_node, and the vehicle board's bench firmware, which applies it to what its own sensors read. */
#pragma once

#include <cstdint>

#include "frame.hpp"
#include "injector.hpp"
#include "sim_signals.hpp"

namespace sdv::sim {

/* Changes a vehicle state frame (type 1) as the test's sensor and wheel faults ask. `reading` counts the vehicle's periods, for what is wrong in single frames.
 * With `measured`, the corners where the test puts no obstacle keep what the sensors read; otherwise they report nothing there. */
void reportFaults(const sdv::injection::Inputs& inputs, uint32_t reading, bool measured, sdv::link::Frame& state);

/* Changes a motion reading as the test asks, given what it would read (`motion`) and what was last read outside a fault (`healthy`). `frontRad` says which way
 * the vehicle is turning. */
void disturbMotion(const sdv::injection::Inputs& inputs, const Motion& healthy, float frontRad, uint32_t reading, Motion& motion);

}  // namespace sdv::sim
