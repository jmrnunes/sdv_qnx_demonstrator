#include "sensors.hpp"

#include <Arduino.h>

#include "pins.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint8_t kImuWhoAmI = 0x75;
constexpr uint8_t kImuPower = 0x6B;
constexpr uint8_t kImuData = 0x3B;       // accelerations, temperature, rates: 7 values of 16 bits, high byte first
constexpr uint8_t kShaftStatus = 0x0B;
constexpr uint8_t kShaftRawAngle = 0x0C;
constexpr uint8_t kBatteryConfig = 0x00;
constexpr uint8_t kBatteryBus = 0x02;

struct Ranger {
    uint8_t trigger;
    uint8_t echo;
};
/* In the order of kCornerNames. The front pair was fitted crossed on the truck: the sensor on the board's "front right" connector (18, 34) sits on the left of the
   vehicle and the one on "front left" (19, 35) on the right (docs/hardware/vehicle_pinout.md), so the pins are listed swapped. */
constexpr std::array<Ranger, kCorners> kRangers{{{18, 34}, {19, 35}, {25, 36}, {23, 39}}};
constexpr uint32_t kEchoTimeoutUs = 20000;   // 3.4 m there and back: a reading must fit its 25 ms slot in the ranger task

template <size_t N>
bool readRegisters(TwoWire& bus, uint8_t address, uint8_t reg, std::array<uint8_t, N>& out)
{
    bus.beginTransmission(address);
    bus.write(reg);
    if (bus.endTransmission(false) != 0) {
        return false;
    }
    if (bus.requestFrom(static_cast<int>(address), static_cast<int>(N)) != static_cast<int>(N)) {
        return false;
    }
    for (uint8_t& byte : out) {
        byte = static_cast<uint8_t>(bus.read());
    }
    return true;
}

int16_t signed16(uint8_t high, uint8_t low) { return static_cast<int16_t>((static_cast<uint16_t>(high) << 8) | low); }

}  // namespace

const std::array<const char*, kCorners> kCornerNames{{"front left", "front right", "rear left", "rear right"}};

bool startMotion(TwoWire& bus)
{
    bus.beginTransmission(kImuAddress);
    bus.write(kImuPower);
    bus.write(static_cast<uint8_t>(0));
    return bus.endTransmission() == 0;
}

bool readMotion(TwoWire& bus, Motion& out)
{
    std::array<uint8_t, 1> identity{};
    std::array<uint8_t, 14> data{};
    if (!readRegisters(bus, kImuAddress, kImuWhoAmI, identity) || !readRegisters(bus, kImuAddress, kImuData, data)) {
        return false;
    }
    out.identity = identity[0];
    for (size_t axis = 0; axis < 3; ++axis) {
        out.accelG[axis] = static_cast<float>(signed16(data[2 * axis], data[(2 * axis) + 1])) / 16384.0F;
        out.rateDegPerS[axis] = static_cast<float>(signed16(data[8 + (2 * axis)], data[9 + (2 * axis)])) / 131.0F;
    }
    out.temperatureC = (static_cast<float>(signed16(data[6], data[7])) / 333.87F) + 21.0F;
    return true;
}

bool readShaftAngle(TwoWire& bus, ShaftAngle& out)
{
    std::array<uint8_t, 1> status{};
    std::array<uint8_t, 2> angle{};
    if (!readRegisters(bus, kSpeedAddress, kShaftStatus, status) || !readRegisters(bus, kSpeedAddress, kShaftRawAngle, angle)) {
        return false;
    }
    out.magnet = (status[0] & 0x20) != 0;
    out.weak = (status[0] & 0x10) != 0;
    out.strong = (status[0] & 0x08) != 0;
    out.counts = static_cast<uint16_t>(((static_cast<uint16_t>(angle[0]) << 8) | angle[1]) & 0x0FFF);
    return true;
}

bool batteryMonitorAsAfterReset(TwoWire& bus)
{
    std::array<uint8_t, 2> raw{};
    return readRegisters(bus, kBatteryAddress, kBatteryConfig, raw) && (raw[0] == 0x39) && (raw[1] == 0x9F);
}

bool readBatteryVolts(TwoWire& bus, float& volts)
{
    std::array<uint8_t, 2> raw{};
    if (!readRegisters(bus, kBatteryAddress, kBatteryBus, raw)) {
        return false;
    }
    volts = static_cast<float>(((static_cast<uint16_t>(raw[0]) << 8) | raw[1]) >> 3) * 0.004F;
    return true;
}

void startRangers()
{
    for (const Ranger& ranger : kRangers) {
        digitalWrite(ranger.trigger, LOW);
        pinMode(ranger.trigger, OUTPUT);
        pinMode(ranger.echo, INPUT);
    }
}

uint32_t readRangeMm(uint8_t corner)
{
    const Ranger& ranger = kRangers[corner % kCorners];
    digitalWrite(ranger.trigger, HIGH);
    delayMicroseconds(10);
    digitalWrite(ranger.trigger, LOW);
    const uint32_t us = pulseIn(ranger.echo, HIGH, kEchoTimeoutUs);
    return (us * 343) / 2000;   // there and back at 343 m/s
}

}  // namespace sdv::vehicle
