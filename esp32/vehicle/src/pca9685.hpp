/* The PCA9685 PWM driver, for the lights and the servos, through its registers (datasheet). 50 Hz, as the servos need. */
#pragma once

#include <Wire.h>

#include <cstdint>

namespace sdv::vehicle {

constexpr uint8_t kPcaChannels = 16;
constexpr uint16_t kPcaFull = 4096;   // on-time in counts of a period: this is fully on

class Pca9685 {
public:
    /* All outputs off first, since the chip keeps them across a restart of the ESP32. False if it does not answer. */
    bool begin(TwoWire& bus);
    /* The on-time of a channel: 0 off, kPcaFull fully on. */
    bool set(uint8_t channel, uint16_t counts);
    /* A servo pulse of `micros` microseconds on a channel. */
    bool pulse(uint8_t channel, uint16_t micros);
    void allOff();
    /* Sets a channel and reads its registers and the chip's prescaler back: true if both are as written. */
    bool verify(uint8_t channel, uint16_t counts);

private:
    bool write(uint8_t reg, uint8_t value);
    bool read(uint8_t reg, uint8_t& value);

    TwoWire* bus_ = nullptr;
};

}  // namespace sdv::vehicle
