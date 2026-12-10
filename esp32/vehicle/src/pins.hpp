/* The vehicle board's pins and I2C addresses (docs/hardware/vehicle_pinout.md). */
#pragma once

#include <array>
#include <cstdint>

namespace sdv::vehicle {

constexpr uint8_t kSdaBus0 = 21;   // PCA9685, motion sensor, battery monitor, display, Pico
constexpr uint8_t kSclBus0 = 22;
constexpr uint8_t kSdaBus1 = 16;   // speed sensor alone
constexpr uint8_t kSclBus1 = 17;

constexpr uint8_t kMotorForwardPin = 14;
constexpr uint8_t kMotorReversePin = 27;
constexpr uint8_t kMotorEnablePin = 26;   // low: motor off

constexpr uint8_t kBeeperPin = 13;

/* The four ultrasonic corners' trigger and echo pins, in the order front left, front right, rear left, rear right. The front pair was fitted crossed on the truck: the sensor
   on the board's "front right" connector (18, 34) sits on the left of the vehicle and the one on "front left" (19, 35) on the right (docs/hardware/vehicle_pinout.md), so
   the pins are listed swapped. */
struct Ranger {
    uint8_t trigger;
    uint8_t echo;
};
constexpr std::array<Ranger, 4> kRangers{{{18, 34}, {19, 35}, {25, 36}, {23, 39}}};

constexpr uint8_t kPcaAddress = 0x40;
constexpr uint8_t kImuAddress = 0x68;       // sold as an MPU9250; the one on the bench answers as an MPU-6500
constexpr uint8_t kBatteryAddress = 0x41;   // INA219
constexpr uint8_t kDisplayAddress = 0x3C;   // OLED
constexpr uint8_t kSpeedAddress = 0x36;     // AS5600, bus 1

}  // namespace sdv::vehicle
