/* The safety path's record as Linux is shown it, through a shared region (qnx/hypervisor/host/log_view.cpp writes, the guest's Logs application reads).
 * Development builds only. The region is: [control page 4 KB][this structure]. The guest creates it and writes the magic; the host writes everything else.
 * The record is a copy, one way: the guest has no way to the record itself. The one thing read back is `request`, the buttons of the Logs application: the
 * host checks it and passes on nothing but one of five words: three for the fault injection of the vehicle, two that switch the core's emergency braking off
 * and on again, for recordings (qnx/safety_core/test_request.hpp).
 *
 * Lines are numbered from 1; line n is in ring[(n - 1) % SHM_LOG_CAP]. A line may be written again (a repeated event is counted on the line it already has).
 * Each entry has its own sequence lock, with 32-bit accesses only (the guest reads through a device mapping): odd while the host writes it. `generation` is a new,
 * non-zero value whenever the host starts the record anew, so that a reader drops what it holds. `beat` goes up while the host is there. */
#ifndef SHM_LOG_H
#define SHM_LOG_H
#include <stdint.h>

#define SHM_LOG_MAGIC 0x474F4C58U   /* "XLOG" */
#define SHM_LOG_CAP 512U            /* lines kept */
#define SHM_LOG_WORDS 30U           /* of text in a line: 120 bytes, Latin-1, ended by a zero byte */

/* What a line is, and so its colour on the screen. */
#define SHM_LOG_PLAIN 0U      /* anything else */
#define SHM_LOG_INJECTED 1U   /* a failure that a test injects */
#define SHM_LOG_REACTION 2U   /* how the system reacts to what happens to it */
#define SHM_LOG_RECOVERY 3U   /* back to normal */
#define SHM_LOG_FLAW 4U       /* something the system should not have done */

/* What the guest may ask of the fault injection. */
#define SHM_LOG_ASK_STOP 0U
#define SHM_LOG_ASK_RUN 1U
#define SHM_LOG_ASK_STRESS 2U
#define SHM_LOG_ASK_AEB_OFF 3U   /* the core's emergency braking off, for recordings, until asked on or the core starts again */
#define SHM_LOG_ASK_AEB_ON 4U

struct shm_log_entry {
    volatile uint32_t sequence;              /* host */
    volatile uint32_t number;                /* of the line; 0: empty */
    volatile uint32_t level;                 /* SHM_LOG_... */
    volatile uint32_t time_ms;               /* of the event, the host's clock since it started */
    volatile uint32_t text[SHM_LOG_WORDS];   /* four characters in a word, the first in the lowest byte */
};

struct shm_log {
    volatile uint32_t magic;        /* guest: the region is ready */
    volatile uint32_t generation;   /* host */
    volatile uint32_t beat;         /* host */
    volatile uint32_t count;        /* host: number of the newest line */
    volatile uint32_t test;         /* host: the test that is running, 0 for none */
    volatile uint32_t request;      /* guest: its last request, a number in the upper 24 bits that grows with each, SHM_LOG_ASK_... in the lowest 8; 0: none */
    volatile uint32_t singles;      /* host: messages lost one at a time while no test ran: counted here instead of taking a line each */
    struct shm_log_entry ring[SHM_LOG_CAP];
};
#endif
