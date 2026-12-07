/* The ADS1115 (16 bit, four inputs) on the remote's I2C bus, read without waiting: `step` is called from every pass of the main loop and does one short transfer
 * at most, so the radio frames keep their period. Single ended inputs against ground, range +/-4.096 V, 475 readings a second. Each input is converted twice and
 * only the second result is kept, since the first one after a change of input still holds some of the previous input. */
#pragma once

#include <cstdint>

namespace sdv::remote {

class Ads1115 {
public:
    /* Starts the bus and asks the chip to answer. False if it does not (the wires of SDA and SCL are the first thing to look at). */
    bool begin(int sda, int scl);

    /* Advances the reading. True when a result is ready: `channel` 0 to 3 and its raw count. */
    bool step(uint8_t& channel, int16_t& raw);

    uint32_t transferFailures() const { return failures_; }

private:
    bool start(uint8_t channel);
    bool done(bool& isDone);
    bool result(int16_t& raw);

    uint8_t channel_ = 0;
    uint8_t phase_ = 0;      // 0: start the first conversion, 1: wait for it, 2: start the second, 3: wait for it and keep it
    uint32_t failures_ = 0;
};

}  // namespace sdv::remote
