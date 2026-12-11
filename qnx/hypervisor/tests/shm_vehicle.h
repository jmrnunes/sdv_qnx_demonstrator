/* What Linux is told of the vehicle, through a shared region (qnx/hypervisor/host/vehicle_view.cpp writes, the guest's user interface reads).
 * The region is: [control page 4 KB][this structure]. The guest creates it and writes the magic; the host writes the values. A copy: the guest has no way to the
 * safety core's data (docs/architecture/fault_injection.md, test 60). Read back are `cruise_request`, what the infotainment proposes about cruise control (the
 * host checks it and writes it where the safety core reads it, and the core decides; docs/architecture/cruise_control.md), and `rear_request`, the rear-steering
 * angle it asks for (checked the same way; docs/architecture/rear_steering.md), and `hazard_request`, its hazard button (checked the same way; the core lights the
 * hazard lights while the screen or the remote asks; qnx/safety_core/hazard_request.hpp).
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
    /* Rear steering (docs/architecture/rear_steering.md). */
    volatile uint32_t gear;            /* host: the vehicle's gear, 'P' 'R' 'N' 'D'; 0 while the drive state is not current */
    volatile int32_t front_deci_deg;   /* host: the front angle the core commands for the driver's steering, 0.1 degree, positive left (guest_view.hpp) */
    volatile uint32_t motion_counter;  /* host: the vehicle's counter of its newest motion sample; 0 while it or the driver's steering is not current */
    volatile uint32_t rear_applying;   /* host: the safety core's report (qnx/safety_core/vehicle_state.hpp, RearSteerReport): 1 while it applies the angle asked for */
    volatile int32_t rear_applied_deci_deg;
    volatile uint32_t rear_age_ms;     /* host: the last round trip the core measured, from the motion sample to the angle reaching it */
    volatile uint32_t rear_request;    /* guest: the lower 16 bits of the motion_counter the angle was computed from in the upper 16 (one word, so that the two
                                          are always read together), the angle in 0.1 degree (int16) in the lower 16; 0: nothing asked */
    /* The hazard lights (since 2026-12-11). */
    volatile uint32_t lights_valid;    /* host: 1 while the safety core's report of the lights it commands is current */
    volatile uint32_t lights;          /* host: those lights (qnx/safety_core/vehicle_state.hpp, LightsReport: 0x20 the hazard lights) */
    volatile uint32_t hazard_request;  /* guest: a number in the upper 16 bits that changes with each request (1 and up), 1 on or 0 off in the lower 16; 0: nothing
                                          asked */
};
#endif
