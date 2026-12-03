/* What Linux is told of the vehicle, through a shared region (qnx/hypervisor/host/vehicle_view.cpp writes, the guest's user interface reads).
 * The region is: [control page 4 KB][this structure]. The guest creates it and writes the magic; the host writes the values. A copy, one way: the guest has no
 * way to the safety core's data (docs/architecture/fault_injection.md, test 60), and what it does to this region affects only itself.
 *
 * A sequence lock with 32-bit accesses only (the guest reads through a device mapping): the host makes `sequence` odd, writes, makes it even; the reader keeps
 * what it read only if the number was even and the same before and after. `beat` goes up with every write, so that a reader can tell a host that stopped. */
#ifndef SHM_VEHICLE_H
#define SHM_VEHICLE_H
#include <stdint.h>

#define SHM_VEHICLE_MAGIC 0x48455658U   /* "XVEH" */

struct shm_vehicle {
    volatile uint32_t magic;           /* guest: the region is ready */
    volatile uint32_t sequence;        /* host */
    volatile uint32_t beat;            /* host: counts its writes */
    volatile uint32_t valid;           /* host: 1 while the vehicle's motion data is current */
    volatile int32_t pitch_deci_deg;   /* as the vehicle reports its attitude (link_frame.md, type 5) */
    volatile int32_t roll_deci_deg;
    volatile int32_t accel_x_cm_s2;    /* forward positive, full-size, gravity removed */
    volatile int32_t accel_y_cm_s2;    /* left positive */
};
#endif
