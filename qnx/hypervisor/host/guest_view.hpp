/* What of the safety core's data Linux is given (C++17, no operating system calls, so the laptop test uses it): the vehicle's motion, for the attitude screen,
 * its speed and cruise control as the core reports it, and for the rear steering the gear, the front angle with its sample's counter and the core's report of
 * the rear; nothing else. vehicle_view.cpp copies it into the guest's region (tests/shm_vehicle.h). */
#ifndef SDV_HOST_GUEST_VIEW_HPP
#define SDV_HOST_GUEST_VIEW_HPP
#include <cstdint>

#include "../../safety_core/vehicle_state.hpp"
#include "../tests/shm_vehicle.h"

namespace sdv::host {

constexpr uint64_t kViewStaleMs = 500U;   // motion data older than this is not current

/* Writes one update into `view` from the core's region as it is at `nowMs` (the host's monotonic clock). `core` may be nullptr: nothing is current then. */
void updateGuestView(const sdv::core::Region* core, uint64_t nowMs, shm_vehicle& view) noexcept;

}  // namespace sdv::host
#endif
