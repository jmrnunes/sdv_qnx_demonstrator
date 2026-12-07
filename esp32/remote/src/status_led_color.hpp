/* The colour of the remote's RGB LED for each state of the link, free of the hardware (status_led.hpp), so that the laptop can test it. */
#pragma once

#include <cstdint>

#include "link_watch.hpp"

namespace sdv::remote {

struct LedDuty {
    uint8_t red;
    uint8_t green;
    uint8_t blue;
};

/* Red: no vehicle heard. Yellow: the vehicle only. Green: the vehicle and the core. Blue is not used. The brightest channel is at maxDuty.
   The green leg has a much smaller resistor than the red one (docs/hardware/remote_pinout.md), so yellow takes green at half: to be judged by eye. */
constexpr LedDuty ledDutyForState(LinkState state, uint8_t maxDuty) noexcept
{
    switch (state) {
    case LinkState::Full:
        return LedDuty{0U, maxDuty, 0U};
    case LinkState::Direct:
        return LedDuty{maxDuty, static_cast<uint8_t>(maxDuty / 2U), 0U};
    case LinkState::None:
    default:
        return LedDuty{maxDuty, 0U, 0U};
    }
}

}  // namespace sdv::remote
