/* The lights and the horn (C++17, no operating system calls): the driver's switches at the remote in, what the vehicle is to light and sound out. The joystick is
 * momentary, so the core keeps the state: a push up or down switches that turn indicator on or off (and the other one off), a push forward the low beam, a pull
 * back the high beam; the horn sounds while the joystick is pressed. A switch held when the remote is first heard counts as no push.
 * Without current demands from the remote the indicators, the horn and the high beam are off; the low beam stays as it was, so that a lost link at night does not
 * leave the vehicle dark. The hazard lights are not here: they are the command's flag (control_logic.hpp). */
#ifndef SDV_CORE_BODY_CONTROLS_HPP
#define SDV_CORE_BODY_CONTROLS_HPP
#include <cstdint>

#include "control_logic.hpp"
#include "vehicle_state.hpp"

namespace sdv::core {

class BodyControls {
public:
    /* Sets the command's `body` bits from the region as it is at `nowMs` (the host's monotonic clock). Call once per command. */
    void apply(const Region& region, uint64_t nowMs, DriveCommand& command) noexcept;

private:
    bool heard_ = false;
    uint8_t buttons_ = 0U;   // as last heard
    uint8_t body_ = 0U;      // what is switched on
};

}  // namespace sdv::core
#endif
