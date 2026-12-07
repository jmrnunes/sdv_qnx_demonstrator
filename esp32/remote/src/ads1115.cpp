/* See ads1115.hpp. */
#include "ads1115.hpp"

#include <Arduino.h>
#include <Wire.h>

namespace sdv::remote {

namespace {

constexpr uint8_t kAddress = 0x48;     // ADDR to ground
constexpr uint8_t kRegResult = 0x00;
constexpr uint8_t kRegConfig = 0x01;
constexpr uint16_t kStart = 0x8000;    // write: start a conversion; read: set when it is finished
constexpr uint16_t kRange4096 = 0x0200;
constexpr uint16_t kSingleShot = 0x0100;
constexpr uint16_t kRate475 = 0x00C0;
constexpr uint16_t kNoComparator = 0x0003;
constexpr uint32_t kBusHz = 400000;

}  // namespace

bool Ads1115::begin(int sda, int scl)
{
    Wire.begin(sda, scl, kBusHz);
    Wire.beginTransmission(kAddress);
    return Wire.endTransmission() == 0;
}

bool Ads1115::start(uint8_t channel)
{
    const uint16_t config = static_cast<uint16_t>(kStart | static_cast<uint16_t>((0x4U + channel) << 12) | kRange4096 | kSingleShot | kRate475 | kNoComparator);
    Wire.beginTransmission(kAddress);
    Wire.write(kRegConfig);
    Wire.write(static_cast<uint8_t>(config >> 8));
    Wire.write(static_cast<uint8_t>(config & 0xFFU));
    return Wire.endTransmission() == 0;
}

bool Ads1115::done(bool& isDone)
{
    Wire.beginTransmission(kAddress);
    Wire.write(kRegConfig);
    if ((Wire.endTransmission() != 0) || (Wire.requestFrom(static_cast<int>(kAddress), 2) != 2)) {
        return false;
    }
    const uint8_t high = static_cast<uint8_t>(Wire.read());
    static_cast<void>(Wire.read());
    isDone = (high & 0x80U) != 0;
    return true;
}

bool Ads1115::result(int16_t& raw)
{
    Wire.beginTransmission(kAddress);
    Wire.write(kRegResult);
    if ((Wire.endTransmission() != 0) || (Wire.requestFrom(static_cast<int>(kAddress), 2) != 2)) {
        return false;
    }
    const uint8_t high = static_cast<uint8_t>(Wire.read());
    const uint8_t low = static_cast<uint8_t>(Wire.read());
    raw = static_cast<int16_t>((static_cast<uint16_t>(high) << 8) | low);
    return true;
}

bool Ads1115::step(uint8_t& channel, int16_t& raw)
{
    bool ok = true;
    bool finished = false;
    switch (phase_) {
        case 0:
        case 2:
            ok = start(channel_);
            phase_ = ok ? static_cast<uint8_t>(phase_ + 1U) : phase_;
            break;
        case 1:
            ok = done(finished);
            phase_ = (ok && finished) ? 2U : phase_;
            break;
        default:
            ok = done(finished);
            if (ok && finished) {
                ok = result(raw);
                if (ok) {
                    channel = channel_;
                    channel_ = static_cast<uint8_t>((channel_ + 1U) % 4U);
                    phase_ = 0;
                    return true;
                }
            }
            break;
    }
    failures_ += ok ? 0U : 1U;
    return false;
}

}  // namespace sdv::remote
