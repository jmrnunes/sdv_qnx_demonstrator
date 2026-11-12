/* Layout shared by shm_guest.c (writer) and shm_host.c (reader). Written for this project (docs/studies/S04).
 * The region is: [control page 4 KB][this header][slot 0 pixels][slot 1 pixels], each slot width*height*4 bytes.
 * Double buffering: frame n goes to slot n&1; `latest` is set to n only after the frame is complete. The writer
 * starts frame n+2 (the same slot as n) only after publishing n+1, so a reader that copies slot n and then finds
 * latest <= n+1 has a whole, unchanged frame. */
#ifndef SHM_FRAME_H
#define SHM_FRAME_H
#include <stdint.h>

#define SHM_FRAME_MAGIC 0x32464d5348434e51ULL   /* "QNCHSMF2" */
#define SHM_CTRL_BYTES  0x1000                  /* control page that prefixes every region (guest_shm.h) */

struct shm_frame_hdr {
    uint64_t magic;
    uint32_t width, height;     /* pixels, 4 bytes each */
    volatile uint64_t latest;   /* number of the newest complete frame, 0 = none yet */
    uint64_t pad[5];            /* pixels start at 64 bytes */
};
#endif
