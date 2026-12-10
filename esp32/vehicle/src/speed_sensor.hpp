/* The truck's speed, from the AS5600 on the central gearbox (bus 1, alone on it; docs/hardware/vehicle_pinout.md). A task of its own, woken by a timer every
 * kReadPeriodUs, reads the raw angle and adds up each step, unwrapped (valid while the shaft turns less than half a turn between two reads). Two speeds come of it:
 *   - over a window: the main loop asks for the speed over the time since it last asked (the frame, the motion sensor);
 *   - each sample's (for the brake, brake_control.hpp): the step over the actual time since the read before, in the truck's own km/h times 10, with a direction
 *     filter: below kLockSample any sign is believed (also how the first direction is set); above it, a sign against the believed one is a reading error, since
 *     the truck cannot turn round without passing near 0, and the sample keeps the believed sign. Clamped to kMaxSample.
 * Positive is forward (the count rises in gear D, seen on the truck 2026-12-09).
 *
 * The arithmetic is in the inline functions below, so the laptop test checks it without the chip. */
#pragma once

#include <cstdint>

namespace sdv::vehicle {

constexpr int kShaftCounts = 4096;            // a turn
constexpr float kSensorToWheel = 0.385F;      // wheel turns per sensor turn: 10 wheel turns under the motor gave 25.96 sensor turns, 4 by hand 10.33 (2026-12-09); to tune on the ground
constexpr float kWheelPerimeterM = 0.34F;     // measured by Jorge, 2026-12-08
constexpr float kSensorToMotor = 3.8F;        // motor turns per sensor turn (Jorge, 2026-12-10)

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

constexpr float kSampleScale = 10.0F;    // a sample's unit: the truck's own km/h times this
constexpr float kLockSample = 10.0F;     // 1 km/h of the truck
constexpr float kMaxSample = 200.0F;

/* One sample's speed from its step (counts) over `elapsedUs`, direction filtered; `direction` (+1, -1, 0 not yet known) is kept between samples. */
inline float sampleSpeed(int step, uint32_t elapsedUs, int8_t& direction)
{
    if (elapsedUs == 0U) {
        return 0.0F;
    }
    float speed = wheelSpeedMps(step, static_cast<float>(elapsedUs) / 1000000.0F) * 3.6F * kSampleScale;
    const int8_t sign = (speed > 0.0F) ? static_cast<int8_t>(1) : ((speed < 0.0F) ? static_cast<int8_t>(-1) : static_cast<int8_t>(0));
    const float size = (speed < 0.0F) ? -speed : speed;
    if (size < kLockSample) {
        direction = sign;
    } else if ((direction != 0) && (sign != 0) && (sign != direction)) {
        speed = size * static_cast<float>(direction);
    } else if (sign != 0) {
        direction = sign;
    }
    return (speed > kMaxSample) ? kMaxSample : ((speed < -kMaxSample) ? -kMaxSample : speed);
}

/* The motor's speed in rpm (its size; the truck has no sensor on the motor itself) from the wheel speed, through the gearbox: the wheel's turns back to the
 * sensor's, times kSensorToMotor. */
inline uint16_t motorRpm(float wheelMps)
{
    const float sensorTurnsPerS = ((wheelMps < 0.0F) ? -wheelMps : wheelMps) / (kSensorToWheel * kWheelPerimeterM);
    const float rpm = sensorTurnsPerS * 60.0F * kSensorToMotor;
    return (rpm >= 65535.0F) ? static_cast<uint16_t>(65535) : static_cast<uint16_t>(rpm + 0.5F);
}

#ifdef ARDUINO
class SpeedSensor {
public:
    static constexpr uint32_t kReadPeriodUs = 800;

    /* Starts bus 1 and the reading task. False if the sensor does not answer (the task is not started then). */
    bool begin();
    /* The speed since the last call, in m/s, signed. False before the first reading. */
    bool speed(uint32_t nowMs, float& mps);
    /* The latest sample: its size, and its direction (+1, -1; 0 within 0.5 of standstill). */
    float sampleSize() const;
    int8_t sampleDirection() const;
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
