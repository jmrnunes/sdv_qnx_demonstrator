/* The vehicle's sensors, each read once when asked: motion sensor, speed sensor's shaft angle, battery monitor and the four ultrasonic corners. Values are as
 * the devices give them, in the units named; nothing is scaled to the full-size vehicle here. */
#pragma once

#include <Wire.h>

#include <array>
#include <cstdint>

namespace sdv::vehicle {

struct Motion {
    uint8_t identity = 0;                  // the device's own: 0x70 MPU-6500, 0x71 MPU-9250
    std::array<float, 3> accelG{};         // x, y, z as the sensor is mounted
    std::array<float, 3> rateDegPerS{};
    float temperatureC = 0.0F;
};

struct ShaftAngle {
    uint16_t counts = 0;       // 0 to 4095 a turn
    bool magnet = false;       // detected
    bool weak = false;
    bool strong = false;
};

/* Wakes the motion sensor (ranges left at 2 g and 250 deg/s). False if it does not answer. */
bool startMotion(TwoWire& bus);
bool readMotion(TwoWire& bus, Motion& out);
bool readShaftAngle(TwoWire& bus, ShaftAngle& out);
/* True if the battery monitor answers with its configuration as after a reset (0x399F). */
bool batteryMonitorAsAfterReset(TwoWire& bus);
/* The battery monitor's bus voltage in volts. */
bool readBatteryVolts(TwoWire& bus, float& volts);

constexpr uint8_t kCorners = 4;
extern const std::array<const char*, kCorners> kCornerNames;   // front left, front right, rear left, rear right
void startRangers();
/* Distance at a corner in mm, or 0 if no echo came back within 3.4 m. Takes up to 20 ms. */
uint32_t readRangeMm(uint8_t corner);

}  // namespace sdv::vehicle
