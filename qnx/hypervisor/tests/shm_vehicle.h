/* What Linux is told of the vehicle, through a shared region (qnx/hypervisor/host/vehicle_view.cpp writes, the guest's user interface reads).
 * The region is: [control page 4 KB][this structure]. The guest creates it and writes the magic; the host writes the values. A copy: the guest has no way to the
 * safety core's data (docs/architecture/fault_injection.md, test 60). The one thing read back is `cruise_request`, what the infotainment proposes about cruise
 * control: the host checks it and writes it where the safety core reads it, and the core decides (docs/architecture/cruise_control.md).
 *
 * A sequence lock with 32-bit accesses only (the guest reads through a device mapping): the host makes `sequence` odd, writes, makes it even; the reader keeps
 * what it read only if the number was even and the same before and after. `beat` goes up with every write, so that a reader can tell a host that stopped. */
#ifndef SHM_VEHICLE_H
#define SHM_VEHICLE_H
#include <stdint.h>

#define SHM_VEHICLE_MAGIC 0x48455658U   /* "XVEH" */

/* A proposal in `cruise_request`: a number in the upper 16 bits that changes with each, one of these in the next 8, a speed in km/h in the lowest 8. */
#define SHM_CRUISE_OFF 0U
#define SHM_CRUISE_ON 1U
#define SHM_CRUISE_SPEED 2U

struct shm_vehicle {
    volatile uint32_t magic;           /* guest: the region is ready */
    volatile uint32_t sequence;        /* host */
    volatile uint32_t beat;            /* host: counts its writes */
    volatile uint32_t valid;           /* host: 1 while the vehicle's motion data is current */
    volatile int32_t pitch_deci_deg;   /* as the vehicle reports its attitude (link_frame.md, type 5) */
    volatile int32_t roll_deci_deg;
    volatile int32_t accel_x_cm_s2;    /* forward positive, full-size, gravity removed */
    volatile int32_t accel_y_cm_s2;    /* left positive */
    volatile uint32_t drive_valid;     /* host: 1 while the speed and the core's report of cruise control are current */
    volatile uint32_t speed_kmh;       /* host: full-size */
    volatile uint32_t cruise_active;   /* host: the report of the safety core (qnx/safety_core/vehicle_state.hpp, CruiseReport) */
    volatile uint32_t cruise_set_kmh;
    volatile uint32_t cruise_target_kmh;
    volatile uint32_t cruise_flags;
    volatile uint32_t cruise_why;
    volatile uint32_t cruise_events;
    volatile uint32_t cruise_request;  /* guest: SHM_CRUISE_..., see above; 0: nothing proposed */
};
#endif
