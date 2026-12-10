/* The truck's speed, from the AS5600 on the central gearbox (bus 1, alone on it; docs/hardware/vehicle_pinout.md). A task of its own reads the raw angle every
 * kReadPeriodMs and adds up each step, unwrapped (valid while the shaft turns less than half a turn between two reads); the main loop asks for the speed over the
 * time since it last asked. Positive is forward (the count rises in gear D, seen on the truck 2026-12-09).
 *
 * The arithmetic is in the inline functions below, so the laptop test checks it without the chip. */
#pragma once

#include <cstdint>

namespace sdv::vehicle {

constexpr int kShaftCounts = 4096;            // a turn
constexpr float kSensorToWheel = 0.385F;      // wheel turns per sensor turn: 10 wheel turns under the motor gave 25.96 sensor turns, 4 by hand 10.33 (2026-12-09); to tune on the ground
constexpr float kWheelPerimeterM = 0.34F;     // measured by Jorge, 2026-12-08

/* The step from one reading to the next, in counts, taking the shorter way round the turn. */
inline int unwrapStep(int previous, int now)
{
    int step = now - previous;
    if (step > (kShaftCounts / 2)) {
        step -= kShaftCounts;
    } else if (step < -(kShaftCounts / 2)) {
        step += kShaftCounts;
    }
    return step;
}

/* Wheel speed in m/s at the truck's own size, from the counts added up over `seconds`. */
inline float wheelSpeedMps(int32_t counts, float seconds)
{
    if (seconds <= 0.0F) {
        return 0.0F;
    }
    return static_cast<float>(counts) / static_cast<float>(kShaftCounts) / seconds * kSensorToWheel * kWheelPerimeterM;
}

#ifdef ARDUINO
class SpeedSensor {
public:
    static constexpr uint32_t kReadPeriodMs = 2;

    /* Starts bus 1 and the reading task. False if the sensor does not answer (the task is not started then). */
    bool begin();
    /* The speed since the last call, in m/s, signed. False before the first reading. */
    bool speed(uint32_t nowMs, float& mps);
    uint32_t reads() const;
    uint32_t fails() const;
    bool magnet() const { return magnet_; }

private:
    bool magnet_ = false;
    int32_t windowTotal_ = 0;
    uint32_t windowAtMs_ = 0;
};
#endif

}  // namespace sdv::vehicle
