#include "pca9685.hpp"

#include <Arduino.h>

#include "pins.hpp"

namespace sdv::vehicle {

namespace {

constexpr uint8_t kMode1 = 0x00;
constexpr uint8_t kMode2 = 0x01;
constexpr uint8_t kPrescale = 0xFE;
constexpr uint8_t kLed0 = 0x06;
constexpr uint8_t kSleep = 0x10;
constexpr uint8_t kAutoIncrement = 0x20;
constexpr uint8_t kRestart = 0x80;
constexpr uint8_t kTotemPole = 0x04;
constexpr uint8_t kPrescale50Hz = 121;   // round(25 MHz / (4096 x 50 Hz)) - 1
constexpr uint32_t kPeriodUs = 20000;

}  // namespace

bool Pca9685::write(uint8_t reg, uint8_t value)
{
    bus_->beginTransmission(kPcaAddress);
    bus_->write(reg);
    bus_->write(value);
    return bus_->endTransmission() == 0;
}

bool Pca9685::read(uint8_t reg, uint8_t& value)
{
    bus_->beginTransmission(kPcaAddress);
    bus_->write(reg);
    if ((bus_->endTransmission(false) != 0) || (bus_->requestFrom(static_cast<int>(kPcaAddress), 1) != 1)) {
        return false;
    }
    value = static_cast<uint8_t>(bus_->read());
    return true;
}

bool Pca9685::verify(uint8_t channel, uint16_t counts)
{
    if (!set(channel, counts)) {
        return false;
    }
    uint8_t prescale = 0;
    uint8_t low = 0;
    uint8_t high = 0;
    const auto offLow = static_cast<uint8_t>(kLed0 + (4 * channel) + 2);
    if (!read(kPrescale, prescale) || !read(offLow, low) || !read(static_cast<uint8_t>(offLow + 1), high)) {
        return false;
    }
    const uint16_t expected = (counts == 0) ? 0x1000 : ((counts >= kPcaFull) ? 0 : counts);
    return (prescale == kPrescale50Hz) && ((static_cast<uint16_t>(high << 8) | low) == expected);
}

bool Pca9685::begin(TwoWire& bus)
{
    bus_ = &bus;
    bool ok = write(kMode1, kAutoIncrement);
    allOff();
    ok = write(kMode2, kTotemPole) && ok;
    ok = write(kMode1, kAutoIncrement | kSleep) && ok;   // the prescale can only be written asleep
    ok = write(kPrescale, kPrescale50Hz) && ok;
    ok = write(kMode1, kAutoIncrement) && ok;
    delay(1);
    ok = write(kMode1, kAutoIncrement | kRestart) && ok;
    allOff();
    return ok;
}

bool Pca9685::set(uint8_t channel, uint16_t counts)
{
    if ((bus_ == nullptr) || (channel >= kPcaChannels)) {
        return false;
    }
    const uint16_t on = (counts >= kPcaFull) ? 0x1000 : 0;                        // full-on bit
    const uint16_t off = (counts == 0) ? 0x1000 : ((counts >= kPcaFull) ? 0 : counts);   // full-off bit
    bus_->beginTransmission(kPcaAddress);
    bus_->write(static_cast<uint8_t>(kLed0 + (4 * channel)));
    bus_->write(static_cast<uint8_t>(on & 0xFF));
    bus_->write(static_cast<uint8_t>(on >> 8));
    bus_->write(static_cast<uint8_t>(off & 0xFF));
    bus_->write(static_cast<uint8_t>(off >> 8));
    return bus_->endTransmission() == 0;
}

bool Pca9685::pulse(uint8_t channel, uint16_t micros)
{
    return set(channel, static_cast<uint16_t>(((static_cast<uint32_t>(micros) * kPcaFull) + (kPeriodUs / 2U)) / kPeriodUs));   // rounded to the nearest count, not down
}

void Pca9685::allOff()
{
    for (uint8_t channel = 0; channel < kPcaChannels; ++channel) {
        set(channel, 0);
    }
}

}  // namespace sdv::vehicle
