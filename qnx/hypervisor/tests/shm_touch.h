/* Touch events from the QNX host to a guest, through a shared region (docs/studies/S06). Written for this project.
 * The region is: [control page 4 KB][this ring]. The guest creates the region and initialises the ring; the host writes
 * events and advances `head`; the guest reads events and advances `tail`. One writer and one reader per field. */
#ifndef SHM_TOUCH_H
#define SHM_TOUCH_H
#include <stdint.h>

#define SHM_TOUCH_MAGIC 0x31484354534d4851ULL   /* "QHSMTCH1" */
#define SHM_TOUCH_CAP   256

enum { TOUCH_DOWN = 1, TOUCH_MOVE = 2, TOUCH_UP = 3 };

struct touch_event { uint32_t seq; int32_t x, y; uint32_t state; };       /* x, y in frame pixels */

struct shm_touch_ring {
    uint64_t magic;
    volatile uint32_t head;        /* host: number of events written */
    volatile uint32_t tail;        /* guest: number of events read */
    volatile uint32_t dropped;     /* host: events not queued because the ring was full */
    uint32_t cap;
    struct touch_event ev[SHM_TOUCH_CAP];
};
#endif
