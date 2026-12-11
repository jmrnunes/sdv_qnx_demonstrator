/* The four ultrasonic corners for the vehicle firmware (pins in pins.hpp, order front left, front right, rear left, rear right), without busy waiting.
 *
 * A task of its own triggers one corner every kSlotMs, so each is read every 100 ms and no corner hears another's echo. The echo's length is timed by an interrupt
 * on the echo pin (both edges), and the task sleeps on a notification until the echo ends or kEchoTimeoutUs passes. Nothing spins while waiting: the earlier
 * reading with pulseIn() busy-waited up to 20 ms per corner on the radio's core and doubled the frames the vehicle missed (S17, step D3).
 *
 * The interrupt takes a rising edge only as the start of an echo when none is under way, and a falling edge only as its end: a short false edge on GPIO 36 or 39
 * (a known trait of those two inputs) is then not taken as an echo. Each corner's readings pass through the middle-of-five filter (range_filter.hpp). */
#pragma once

#include <array>
#include <cstdint>

namespace sdv::vehicle {

struct CornerRanges {
    std::array<uint32_t, 4> mm{};   // at the model's size; 0: no echo within range
    bool current = false;           // all four were read within the last kCurrentMs
};

/* Sets the pins, the interrupts and starts the task. False if the task cannot be made. */
bool startCornerRangers();
CornerRanges cornerRanges(uint32_t nowMs);
/* Readings that ended by timeout (no echo within range), all corners together: a count, for the measurements. */
uint32_t cornerTimeouts();

}  // namespace sdv::vehicle
