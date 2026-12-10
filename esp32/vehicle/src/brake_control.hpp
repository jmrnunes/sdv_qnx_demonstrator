/* The truck's brake: what the motor does while the command asks for brake. C++17, no hardware, so the laptop test (selftest/brake_selftest.cpp) runs the same
 * code. The caller (vehicle_main.cpp) calls step() every kTickMs while the command's brake is above 0, and reset() otherwise, and puts the answer on the motor
 * (traction.hpp).
 *
 *   - In P and N the brake does nothing to the motor (it coasts); in D and R it pushes the motor against the gear's direction ("reverse thrust"). Shorting the
 *     motor only takes its own back-EMF and is too weak to stop the truck.
 *   - The push is in proportion to the brake, up to kThrustMaxPct at 100 %, with no floor.
 *   - The push lasts only while the truck still moves: speed (magnitude) at or above kStopMps. Braking from a stop therefore never pushes.
 *   - The duty follows its target at kThrustRampPctPerS, not in one jump.
 * The values are first choices, to be tuned on the truck. */
#pragma once

#include <cstdint>

namespace sdv::vehicle {

struct BrakeInput {
    uint8_t brakePct = 0;
    char gear = 'P';            // the engaged gear: 'P', 'R', 'N' or 'D'
    float speedMps = 0.0F;      // signed; only its size is used
};

class BrakeControl {
public:
    static constexpr uint32_t kTickMs = 20;
    static constexpr float kThrustMaxPct = 50.0F;
    static constexpr float kThrustRampPctPerS = 1000.0F;
    static constexpr float kStopMps = 0.0278F;   // 0.1 km/h at the truck's size

    /* One tick with the brake above 0: the push, in percent of full duty, against the gear (0: the motor coasts). */
    float step(const BrakeInput& in);
    /* No brake: the push is forgotten. */
    void reset() { dutyPct_ = 0.0F; }

    float dutyPct() const { return dutyPct_; }

private:
    float dutyPct_ = 0.0F;
};

}  // namespace sdv::vehicle
