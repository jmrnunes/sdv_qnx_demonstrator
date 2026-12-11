/* What of the safety core's data Linux is given (C++17, no operating system calls, so the laptop test uses it): the vehicle's motion, for the attitude screen,
 * its speed and cruise control as the core reports it, and for the rear steering the gear, the front angle the core commands for the driver's steering, the
 * counter of the newest motion sample and the core's report of the rear, and the lights the core commands (for the hazard button); nothing else. vehicle_view.cpp copies it into the guest's region (tests/shm_vehicle.h).
 *
 * The front angle is computed here from the remote's demand, as the core makes its command of it, rather than taken from the angle the vehicle reports: the
 * vehicle does not measure that angle, it converts the command it received with its steering table, and it reports it a frame and a radio trip later. Taken
 * from the demand, the rear-steering mode's angle starts as soon as the front's command does (docs/architecture/rear_steering.md). */
#ifndef SDV_HOST_GUEST_VIEW_HPP
#define SDV_HOST_GUEST_VIEW_HPP
#include <cstdint>

#include "../../safety_core/vehicle_state.hpp"
#include "../tests/shm_vehicle.h"

namespace sdv::host {

constexpr uint64_t kViewStaleMs = 500U;   // motion data older than this is not current

/* The driver's steering with the trim, as the core commands it (control_logic.cpp: the trim limited to kTrimAuthorityPct of the range, the sum to the range).
 * The same rule as the core's; the core's function is internal to it, and the core is not changed for the rear steering. */
int8_t commandedSteeringPct(const sdv::core::RemoteDemands& remote) noexcept;
/* The front wheels' angle for a steering command, in 0.1 degree, positive left: the calibration's steering table, as the vehicle converts it. */
int16_t frontDeciDeg(int8_t steeringPct) noexcept;

/* Writes one update into `view` from the core's region as it is at `nowMs` (the host's monotonic clock). `core` may be nullptr: nothing is current then. */
void updateGuestView(const sdv::core::Region* core, uint64_t nowMs, shm_vehicle& view) noexcept;

}  // namespace sdv::host
#endif
