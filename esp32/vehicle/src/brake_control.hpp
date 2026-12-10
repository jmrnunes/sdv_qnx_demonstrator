/* The truck's brake: what the motor does while the command asks for brake. C++17, no hardware, so the laptop test (selftest/brake_selftest.cpp) runs the same
 * code. The caller (vehicle_main.cpp) calls step() every kTickMs while the command's brake is above 0, and reset() otherwise, and puts the answer on the motor
 * (traction.hpp).
 *
 * How it brakes, in order of what decides:
 *   - In P and N the brake does nothing to the motor (it coasts); in D and R it pushes the motor against the gear's direction ("reverse thrust"). Shorting the
 *     motor (both bridge legs at the same duty) only takes its own back-EMF and is too weak to stop the truck, so it is kept for the last-resort pulse below.
 *   - The push is in proportion to the brake, up to kThrustMaxPct at 100 %, with no floor (a light brake gives a light push). Full duty against a motor still
 *     turning drives current against its back-EMF, which overshoots into reversing the truck and can disturb the supply; hence the cap.
 *   - The push lasts only while the truck still moves: speed (magnitude) at or above kStopMps. Once stopped there is nothing to brake, and pushing more would
 *     drive the truck backward. Braking from a stop therefore never pushes. Direction is not used for this: a wheel slipping backward under hard braking does
 *     not mean the truck has stopped.
 *   - The duty follows its target at kThrustRampPctPerS, not in one jump, also when it falls to 0 at the stop: cutting the current through the winding at once
 *     is a real electrical event.
 *   - Time limit: if the truck reads "still moving" for kMaxContinuousMs without ever reading stopped, the speed reading is taken as wrong (a frozen sensor) and
 *     the push stops for the rest of this brake.
 *   - Anti-lock style authority: when the travel direction (filtered, see SpeedDirection) turns against the one seen when this push began, the push has
 *     overshot into driving the truck the other way. A cap on the duty then falls fast (kAuthorityBackoffPctPerS) and comes back slowly
 *     (kAuthorityReapplyPctPerS) once the direction agrees again. It is a cap, not a factor: braking harder can never exceed it. The starting direction is
 *     taken at the first tick that has one, not only the first tick: a brake often starts at a crawl, where the direction is not known yet.
 *   - Last resort, once per brake: when the cap is at 0 and the direction still disagrees, and the accelerometer confirms a real force (forward acceleration
 *     beyond kPulseAccelMps2, with the same sign as when the push began), one short-brake pulse of kPulseDutyPct for kPulseMs. A short brake only resists
 *     motion, either way, so it cannot push the truck the wrong way even if the reading is wrong. Without the accelerometer's confirmation the speed reading
 *     is not trusted and the motor coasts.
 *   - The state of one brake is kept until the brake falls to kReleasePct or below (not exactly 0, so a small rest value still counts as released).
 * The values are first choices, to be tuned on the truck. */
#pragma once

#include <cstdint>

namespace sdv::vehicle {

/* The direction of travel from the signed wheel speed, with a plausibility filter: below kLockMps any sign is believed (that is also how the first direction is
 * set); above it, a sign against the last believed one is a reading error (the truck cannot turn round without passing near 0) and the speed keeps the believed
 * sign. */
class SpeedDirection {
public:
    static constexpr float kLockMps = 0.278F;   // 1 km/h at the truck's size

    /* The signed speed in, the filtered signed speed out. */
    float filter(float mps);
    /* +1 forward, -1 backward, 0 not known yet. */
    int8_t direction() const { return direction_; }

private:
    int8_t direction_ = 0;
};

enum class BrakeDrive : uint8_t {
    Coast,    // motor off
    Thrust,   // push against the gear's direction at dutyPct
    Short,    // both bridge legs at dutyPct
};

struct BrakeOutput {
    BrakeDrive drive = BrakeDrive::Coast;
    float dutyPct = 0.0F;
};

struct BrakeInput {
    uint8_t brakePct = 0;
    char gear = 'P';            // the engaged gear: 'P', 'R', 'N' or 'D'
    float speedMps = 0.0F;      // filtered by SpeedDirection, signed
    int8_t direction = 0;       // SpeedDirection::direction()
    float accelXMps2 = 0.0F;    // forward axis of the motion sensor, gravity removed
    uint32_t nowMs = 0;
};

class BrakeControl {
public:
    static constexpr uint32_t kTickMs = 20;
    static constexpr float kThrustMaxPct = 50.0F;
    static constexpr float kThrustRampPctPerS = 1000.0F;
    static constexpr float kStopMps = 0.0278F;           // 0.1 km/h at the truck's size
    static constexpr uint32_t kMaxContinuousMs = 2000;
    static constexpr uint8_t kReleasePct = 2;
    static constexpr float kAuthorityBackoffPctPerS = 2000.0F;
    static constexpr float kAuthorityReapplyPctPerS = 150.0F;
    static constexpr float kPulseDutyPct = 20.0F;
    static constexpr uint32_t kPulseMs = 100;
    static constexpr float kPulseAccelMps2 = 1.471F;     // 0.15 g

    /* One tick with the brake above 0. */
    BrakeOutput step(const BrakeInput& in);
    /* The brake at or below kReleasePct: forget this brake. step() also does it itself. */
    void reset();

    float dutyPct() const { return dutyPct_; }
    float authorityPct() const { return authorityPct_; }
    bool timedOut() const { return timedOut_; }
    bool pulseFired() const { return pulseFired_; }

private:
    float dutyPct_ = 0.0F;
    float authorityPct_ = 100.0F;
    uint32_t pushStartMs_ = 0;
    bool pushing_ = false;          // an unbroken stretch of "still moving" is under way
    bool timedOut_ = false;
    int8_t startDirection_ = 0;
    float startAccelMps2_ = 0.0F;
    bool pulseFired_ = false;
    bool pulseOn_ = false;
    uint32_t pulseStartMs_ = 0;
};

}  // namespace sdv::vehicle
