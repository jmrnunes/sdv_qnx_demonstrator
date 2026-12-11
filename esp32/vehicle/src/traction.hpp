/* The traction motor on the BTS7960 (docs/hardware/vehicle_pinout.md): forward is PWM on RPWM, reverse PWM on LPWM, the other line low, and the enable high only
 * while it drives. Everything else leaves the motor off (the enable low, both lines low), so it coasts. The caller decides when the motor may run. */
#pragma once

#include <cstdint>

namespace sdv::vehicle {

/* Inertia on the throttle: the duty rises as soon as the throttle asks for more, but falls toward a lower target at most kCoastDownPctPerS, so the wheels slow
 * down gradually when the throttle is let off, as a heavier vehicle would. The answer for `current` (the duty now) after `seconds`. */
constexpr float kCoastDownPctPerS = 12.5F;   // a duty of 50 % falls to 0 in 4 s (Jorge, 2026-12-10: 3 to 5 s; 1.4 s at 35 %/s was too quick)
inline float coastDown(float current, float target, float seconds)
{
    if (target >= current) {
        return target;
    }
    const float lowest = current - (kCoastDownPctPerS * seconds);
    return (lowest > target) ? lowest : target;
}

class Traction {
public:
    /* Pins low (motor off) and the two PWM channels attached. */
    void begin();
    /* Gear 'D' drives forward and 'R' backward. Any throttle above 0 gives at least the start duty (set by driving), rising in a straight line to that direction's
     * limit at a throttle of 100. Less throttle than before: the duty falls gradually (coastDown), down to 0 for no throttle. At once off: `allowed` false,
     * another gear, or a change between D and R. `nowMs` times the fall. */
    void drive(char gear, uint8_t throttlePct, bool allowed, uint32_t nowMs);
    void off();
    /* For the brake (brake_control.hpp): a push at `dutyPct` (0 to 100, fractions kept), forward or backward, without the limits. */
    void push(bool forward, float dutyPct);
    /* For the brake: both bridge legs at `dutyPct`, the enable high: the motor is shorted through the bridge and only resists motion, either way. */
    void shortBrake(float dutyPct);
    /* For measuring the motor: a duty, in percent of full, positive forward and negative backward (100 at most), without the limits. */
    void driveRaw(int signedDutyPct);
    /* The most duty, in percent of full, that a throttle of 100 gives, forward and in reverse: 50 and 40 until set (Jorge, 2026-12-10; 40 and 40 before); 100 at the most. */
    void setLimitsPct(uint8_t forward, uint8_t reverse)
    {
        forwardLimitPct_ = (forward > 100) ? static_cast<uint8_t>(100) : forward;
        reverseLimitPct_ = (reverse > 100) ? static_cast<uint8_t>(100) : reverse;
    }
    /* The duty a throttle just above 0 gives, forward and in reverse: 10 and 12 until set (chosen by driving, wheels off the ground, 2026-12-09; the motor first turned at 14 to 17). */
    void setStartDutiesPct(uint8_t forward, uint8_t reverse)
    {
        forwardStartPct_ = (forward > 100) ? static_cast<uint8_t>(100) : forward;
        reverseStartPct_ = (reverse > 100) ? static_cast<uint8_t>(100) : reverse;
    }
    uint8_t forwardStartPct() const { return forwardStartPct_; }
    uint8_t reverseStartPct() const { return reverseStartPct_; }
    uint8_t forwardLimitPct() const { return forwardLimitPct_; }
    uint8_t reverseLimitPct() const { return reverseLimitPct_; }
    /* What the motor is doing: duty in percent of full, positive forward, negative backward (rounded down); 0 while shorted (see shorted()). */
    int dutyPct() const { return dutyPct_; }
    bool shorted() const { return shorted_; }

private:
    uint8_t forwardStartPct_ = 10;
    uint8_t reverseStartPct_ = 12;
    uint8_t forwardLimitPct_ = 50;
    uint8_t reverseLimitPct_ = 40;
    int dutyPct_ = 0;
    bool shorted_ = false;
    float coastPct_ = 0.0F;      // the duty of drive(), with its fall (coastDown); 0 after anything else drove the motor
    char coastGear_ = 0;
    uint32_t coastAtMs_ = 0;
};

}  // namespace sdv::vehicle
