#include "status_led.hpp"

#include <Arduino.h>

#include "status_led_color.hpp"

namespace sdv::remote {

namespace {

constexpr uint8_t kRedPin = 19;
constexpr uint8_t kGreenPin = 18;
constexpr uint8_t kBluePin = 23;
constexpr uint8_t kRedChannel = 0;     // PWM channels of the ESP32's LEDC
constexpr uint8_t kGreenChannel = 1;
constexpr uint8_t kBlueChannel = 2;
constexpr uint32_t kPwmHz = 5000;
constexpr uint8_t kPwmBits = 8;        // duty 0..255

void attach(uint8_t pin, uint8_t channel)
{
    ledcSetup(channel, kPwmHz, kPwmBits);
    ledcAttachPin(pin, channel);
    ledcWrite(channel, 0);
}

}  // namespace

void StatusLed::begin()
{
    attach(kRedPin, kRedChannel);
    attach(kGreenPin, kGreenChannel);
    attach(kBluePin, kBlueChannel);
}

void StatusLed::show(LinkState state)
{
    const LedDuty duty = ledDutyForState(state, kMaxDuty);
    ledcWrite(kRedChannel, duty.red);
    ledcWrite(kGreenChannel, duty.green);
    ledcWrite(kBlueChannel, duty.blue);
}

}  // namespace sdv::remote
