/* Guest side of the shared-memory frame test (docs/studies/S04, step 3). Runs in the QNX guest.
 *   shm_guest <factory-paddr-hex> <intr> <name> <width> <height> <seconds> <fps (0 = as fast as possible)> [mode]
 * Finds or creates the region <name> through the shmem vdev's factory page (MMIO variant: `loc` and `intr`
 * in the guest's qvm configuration), then writes frames (double buffered, see shm_frame.h) at <fps> for <seconds> and reports the rate.
 * mode 0 (default): every frame is one colour derived from the frame number, so a reader can check frames.
 * mode 1: a picture (colour bars and a moving white box) for looking at on a screen.
 * Register use follows <qvm/guest_shm.h> and QNX's sample program ghstest.c in the hypervisor guest BSP
 * (shmem-guest); the frame logic is this project's own. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <qvm/guest_shm.h>
#include "shm_frame.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

int main(int argc, char **argv)
{
    if (argc < 8 || argc > 9) { fprintf(stderr, "usage: %s paddr intr name width height seconds fps [mode]\n", argv[0]); return 2; }
    uint64_t factory_pa = strtoull(argv[1], NULL, 16);
    const char *name = argv[3];
    uint32_t w = atoi(argv[4]), h = atoi(argv[5]);
    double secs = atof(argv[6]), fps = atof(argv[7]);
    int mode = argc == 9 ? atoi(argv[8]) : 0;
    size_t pix_bytes = (size_t)w * h * 4, region = SHM_CTRL_BYTES + sizeof(struct shm_frame_hdr) + 2 * pix_bytes;
    size_t pages = (region + 4095) / 4096;

    if (ThreadCtl(_NTO_TCTL_IO, NULL) == -1) { perror("ThreadCtl (run as root)"); return 1; }
    volatile struct guest_shm_factory *f = mmap(NULL, 0x1000, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_PHYS, NOFD, factory_pa);
    if (f == MAP_FAILED) { perror("map factory"); return 1; }
    if (f->signature != GUEST_SHM_SIGNATURE) { printf("bad signature %llx\n", (unsigned long long)f->signature); return 1; }

    strncpy((char *)f->name, name, GUEST_SHM_MAX_NAME - 1);
    guest_shm_create(f, pages);                       /* size is in 4 KB pages (guest_shm.h); creates the region if absent */
    printf("factory status %u, control page at 0x%llx, %zu pages requested (%zu bytes)\n",
           f->status, (unsigned long long)f->shmem, pages, region);
    if (f->status != GSS_OK) return 1;

    uint8_t *base = mmap(NULL, region, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_PHYS, NOFD, f->shmem);
    if (base == MAP_FAILED) { perror("map region"); return 1; }
    struct shm_frame_hdr *hdr = (struct shm_frame_hdr *)(base + SHM_CTRL_BYTES);
    uint32_t *slot[2] = { (uint32_t *)(hdr + 1), (uint32_t *)(hdr + 1) + (size_t)w * h };
    hdr->latest = 0;
    hdr->magic = SHM_FRAME_MAGIC; hdr->width = w; hdr->height = h;

    uint32_t *bg = NULL;                               /* mode 1: the bars, drawn once */
    if (mode == 1) {
        static const uint32_t bars[8] = { 0xff0000ff, 0xff00ff00, 0xffff0000, 0xff00ffff, 0xffff00ff, 0xffffff00, 0xff808080, 0xff202020 };   /* R,G,B order of the Screen format is checked on the panel */
        bg = malloc(pix_bytes);
        if (!bg) { perror("malloc"); return 1; }
        for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++) bg[(size_t)y * w + x] = bars[x * 8 / w];
    }
    double t0 = now(), tlast = t0, next = t0; uint64_t n = 0, nlast = 0;
    while (now() - t0 < secs) {
        n++;
        uint32_t *pix = slot[n & 1];
        if (mode == 1) {
            memcpy(pix, bg, pix_bytes);
            uint32_t bx = (uint32_t)((n * 8) % (w - 100)), by = h / 2 - 50;
            for (uint32_t y = by; y < by + 100; y++) for (uint32_t x = bx; x < bx + 100; x++) pix[(size_t)y * w + x] = 0xffffffff;
        } else {
            uint32_t v = (uint32_t)n * 0x01010101u;   /* whole frame is one value derived from n: a bad frame is visible */
            for (size_t i = 0; i < (size_t)w * h; i++) pix[i] = v;
        }
        __asm__ volatile("dmb ish" ::: "memory");     /* pixels before the publish */
        hdr->latest = n;
        double t = now();
        if (fps > 0) {                                /* pace: sleep until the next frame time */
            next += 1.0 / fps;
            double wait = next - t;
            if (wait > 0) { struct timespec ts = { (time_t)wait, (long)((wait - (time_t)wait) * 1e9) }; nanosleep(&ts, NULL); }
            else next = t;                            /* running late: do not try to catch up */
        }
        t = now();
        if (t - tlast >= 2.0) { printf("guest wrote %llu frames, %.1f fps\n", (unsigned long long)n, (n - nlast) / (t - tlast)); tlast = t; nlast = n; }
    }
    printf("guest done: %llu frames in %.1f s = %.1f fps (%ux%u)\n", (unsigned long long)n, now() - t0, n / (now() - t0), w, h);
    return 0;
}
