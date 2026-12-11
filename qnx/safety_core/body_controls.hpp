/* The lights and the horn (C++17, no operating system calls): the driver's switches at the remote in, what the vehicle is to light and sound out. The joystick is
 * momentary, so the core keeps the state: a push up or down switches that turn indicator on or off (and the other one off), a push forward the low beam; the horn
 * sounds while the joystick is pressed. A pull back works the high beam two ways: with the low beam on, it switches the high beam on or off (it stays); with the low beam off,
 * the high beam is lit only while the stick is held back (a flash). Switching the low beam off puts a latched high beam out. A switch held when the remote is first heard counts as no push.
 * Without current demands from the remote the indicators, the horn and the high beam are off; the low beam stays as it was, so that a lost link at night does not
 * leave the vehicle dark. The hazard lights are the command's flag (control_logic.hpp: the remote's switch, and the safe state); the infotainment's button
 * adds to it (hazard_request.hpp): the flag is set while either asks. The screen's request stays as last asked, also if Linux stops: the remote's switch and
 * the screen's button each switch only their own part. */
#ifndef SDV_CORE_BODY_CONTROLS_HPP
#define SDV_CORE_BODY_CONTROLS_HPP
#include <cstdint>

#include "control_logic.hpp"
#include "vehicle_state.hpp"

namespace sdv::core {

/* The command's lights in the drive state's `lights` bits (vehicle_state.hpp): the indicators and the beams from `body`, the brake lamp while the command brakes, the
 * hazard lights from its flag. The horn is not a light. */
uint8_t commandedLights(const DriveCommand& command) noexcept;

class BodyControls {
public:
    /* Sets the command's `body` bits from the region as it is at `nowMs` (the host's monotonic clock). Call once per command. */
    void apply(const Region& region, uint64_t nowMs, DriveCommand& command) noexcept;
    /* The infotainment's hazard button: on or off from now (hazard_port.hpp). */
    void askHazard(bool on) noexcept { screenHazard_ = on; }
    bool screenHazard() const noexcept { return screenHazard_; }

private:
    bool screenHazard_ = false;
    bool heard_ = false;
    bool highLatched_ = false;   // the high beam was switched on with the low beam on
    uint8_t buttons_ = 0U;   // as last heard
    uint8_t body_ = 0U;      // what is switched on
};

}  // namespace sdv::core
#endif
