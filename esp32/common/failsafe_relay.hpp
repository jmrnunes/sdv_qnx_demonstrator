/* The gateway's failsafe (docs/architecture/link_frame.md, type 4): when the safety core is out, the gateway turns each frame of the remote's demands (type 3) into a
 * drive command (type 4, sent as the core's unit 3, error code kErrorCoreOut), so the vehicle stays driveable. C++17, no operating system, no heap, so the gateway
 * firmware and the laptop test use the same code.
 *
 * It drives normally, as the core would with nothing to correct:
 *   - throttle, brake and gear as the driver asks (no throttle while braking, as the core does);
 *   - the steering with the trim added at kTrimAuthorityPct (20 %, Jorge 2026-12-10; the core's the same since 2026-12-11, decisions A-022);
 *   - the rear wheels as a set with the front, turned the opposite way: the same angle as the front's from the calibrated table, mirrored;
 *   - the hazard lights from the hazard button;
 *   - lights and horn from the joystick, with the same rules as the core's body controls (qnx/safety_core/body_controls.hpp).
 * None of the core's protections (emergency braking, gear interlock, stability control) is here: that is what "the core is out" means, and the error code tells
 * the vehicle so. Without remote frames the gateway sends nothing, and the vehicle's own 500 ms rule puts it in its safe state. */
#pragma once

#include <cstdint>

#include "frame.hpp"
#include "sim_signals.hpp"

namespace sdv::esp32 {

class FailsafeRelay {
public:
    static constexpr int kTrimAuthorityPct = 20;   // Jorge, 2026-12-10; the core uses the same since 2026-12-11 (qnx/safety_core/control_logic.hpp)

    /* One remote frame in (already decoded: unit 2, type 3, the right length), the drive command out. False (and `command` untouched) if the frame is not
     * the remote's demands. The caller sets counter and timestamp of the frame it sends. */
    bool relay(const sdv::link::Frame& remote, sdv::sim::DriveCommand& command);

    /* After a silence of the remote (the caller decides how long), a joystick held when it is heard again counts as no push, as in the core. */
    void forgetButtons() { heard_ = false; }

private:
    uint8_t body(uint8_t buttons);

    bool heard_ = false;
    bool highLatched_ = false;
    uint8_t buttons_ = 0;
    uint8_t body_ = 0;
};

}  // namespace sdv::esp32
