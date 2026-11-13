/* Crude infotainment for the Linux guest (docs/studies/S06). Runs inside the guest (static aarch64 Linux program).
 *   lx_ui <factory-paddr-hex> <frames-name> <touch-name> <seconds (0 = forever)> <fps> [copy: u64|memcpy]
 * Creates two shared regions through the shmem vdev's factory page (MMIO, /dev/mem): one for frames (layout in
 * tests/shm_frame.h, 1280 x 800, two slots) and one for touch events (tests/shm_touch.h). Draws infotainment_ui.h into
 * ordinary memory, copies the frame into the shared slot, publishes it, and reads touch events the host forwards.
 * The copy into the shared region goes through a /dev/mem mapping, which the kernel maps as device memory: `u64` copies
 * with plain 64-bit stores, `memcpy` uses the C library (this is risk R2's bulk-access question). */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include "infotainment_ui.h"
#include "../tests/shm_frame.h"
#include "../tests/shm_touch.h"

#define W 1280
#define H 800
#define GUEST_SHM_SIGNATURE 0x4d534732474d5651ULL
/* Factory page registers (offsets as in <qvm/guest_shm.h>; confirmed on the Pi with devmem, docs/studies/S05). */
struct factory { volatile uint64_t signature, shmem; volatile uint32_t vector, status, size; volatile uint32_t name[8]; volatile uint32_t find, flags; };

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

/* Create (or find) a region of `bytes` bytes after its control page; returns the mapping of the control page onwards. */
static uint8_t *make_region(int memfd, struct factory *f, const char *name, size_t bytes)
{
    char tmp[32] = { 0 }; strncpy(tmp, name, 31);
    for (int i = 0; i < 8; i++) { uint32_t w; memcpy(&w, tmp + 4 * i, 4); f->name[i] = w; }     /* 32-bit stores: device memory */
    size_t pages = (SHM_CTRL_BYTES + bytes + 4095) / 4096;
    f->size = (uint32_t)pages;                                  /* writing the size creates the region */
    if (f->status != 0) { fprintf(stderr, "region %s: status %u\n", name, f->status); exit(1); }
    uint64_t pa = f->shmem;
    uint8_t *p = mmap(NULL, pages * 4096, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, (off_t)pa);
    if (p == MAP_FAILED) { perror("mmap region"); exit(1); }
    printf("lx_ui: region %s at 0x%llx, %zu pages\n", name, (unsigned long long)pa, pages);
    return p;
}

/* Copy n bytes (a multiple of 8, both pointers 8-byte aligned) with 64-bit stores, or with memcpy. */
static void copy_out(uint8_t *dst, const uint8_t *src, size_t n, int use_memcpy)
{
    if (use_memcpy) { memcpy(dst, src, n); return; }
    volatile uint64_t *d = (volatile uint64_t *)dst; const uint64_t *s = (const uint64_t *)src;
    for (size_t i = 0; i < n / 8; i++) d[i] = s[i];
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc < 6) { fprintf(stderr, "usage: %s factory-hex frames-name touch-name seconds fps [u64|memcpy]\n", argv[0]); return 2; }
    uint64_t fpa = strtoull(argv[1], NULL, 16); double secs = atof(argv[4]), fps = atof(argv[5]);
    int use_memcpy = argc > 6 && strcmp(argv[6], "memcpy") == 0;

    int memfd = open("/dev/mem", O_RDWR | O_SYNC);
    if (memfd < 0) { perror("/dev/mem"); return 1; }
    struct factory *fac = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, memfd, (off_t)fpa);
    if (fac == MAP_FAILED) { perror("mmap factory"); return 1; }
    if (fac->signature != GUEST_SHM_SIGNATURE) { printf("lx_ui: bad factory signature\n"); return 1; }

    size_t pixb = (size_t)W * H * 4;
    uint8_t *fr = make_region(memfd, fac, argv[2], sizeof(struct shm_frame_hdr) + 2 * pixb);
    uint8_t *tr = make_region(memfd, fac, argv[3], sizeof(struct shm_touch_ring));
    struct shm_frame_hdr *hdr = (struct shm_frame_hdr *)(fr + SHM_CTRL_BYTES);
    struct shm_touch_ring *ring = (struct shm_touch_ring *)(tr + SHM_CTRL_BYTES);
    uint8_t *slot[2] = { (uint8_t *)(hdr + 1), (uint8_t *)(hdr + 1) + pixb };
    hdr->width = W; hdr->height = H; hdr->latest = 0; hdr->magic = SHM_FRAME_MAGIC;
    ring->head = 0; ring->tail = 0; ring->dropped = 0; ring->cap = SHM_TOUCH_CAP; ring->magic = SHM_TOUCH_MAGIC;
    printf("lx_ui: frames %dx%d at %.0f fps, copy %s; touch ring at %p, magic read back 0x%llx\n", W, H, fps, use_memcpy ? "memcpy" : "u64", (void *)ring, (unsigned long long)ring->magic);

    uint32_t *back = aligned_alloc(64, pixb); fb_t f = { back, W, H, W };
    info_state_t st = { .selected = -1, .volume = 0.5 };
    int in_slider = 0; uint32_t last_seq = 0, seq_gaps = 0;
    double t0 = now(), tl = t0, next = t0, tdraw = 0, tcopy = 0; uint64_t n = 0, nl = 0;
    while (secs <= 0 || now() - t0 < secs) {
        /* touch: parse every event the host queued */
        while (ring->tail != ring->head) {
            const volatile struct touch_event *src = &ring->ev[ring->tail % SHM_TOUCH_CAP];
            struct touch_event e = { src->seq, src->x, src->y, src->state };        /* field by field: no wide load from device memory */
            __sync_synchronize(); ring->tail = ring->tail + 1;
            if (last_seq && e.seq != last_seq + 1) seq_gaps++;
            last_seq = e.seq; st.events++; st.touch_x = e.x; st.touch_y = e.y;
            if (e.state == TOUCH_DOWN) {
                st.touch_down = 1;
                int b = info_hit_button(e.x, e.y); if (b >= 0) st.selected = b;
                in_slider = info_hit_slider(e.x, e.y);
            } else if (e.state == TOUCH_UP) { st.touch_down = 0; in_slider = 0; }
            if (in_slider && e.state != TOUCH_UP) { double v = (e.x - IN_SLIDER_X) / (double)IN_SLIDER_W; st.volume = v < 0 ? 0 : v > 1 ? 1 : v; }
        }
        ring->magic = SHM_TOUCH_MAGIC; ring->cap = SHM_TOUCH_CAP;      /* again every frame, so a reader that opens late (or sees an old copy) finds it */
        st.dropped = ring->dropped; st.frame = n + 1; st.uptime_s = (int)(now() - t0);
        double d0 = now(); info_draw(&f, &st); tdraw += now() - d0;
        n++;
        double c0 = now(); copy_out(slot[n & 1], (const uint8_t *)back, pixb, use_memcpy); tcopy += now() - c0;
        __sync_synchronize(); hdr->latest = n;
        double t = now();
        if (fps > 0) { next += 1.0 / fps; double w = next - t; if (w > 0) { struct timespec ts = { (time_t)w, (long)((w - (time_t)w) * 1e9) }; nanosleep(&ts, NULL); } else next = t; }
        t = now();
        if (t - tl >= 2.0) {
            printf("lx_ui: %.1f fps, draw %.1f ms, copy %.1f ms, touch events parsed %llu, sequence gaps %u, host dropped %u\n",
                   (n - nl) / (t - tl), 1000 * tdraw / (n - nl), 1000 * tcopy / (n - nl), (unsigned long long)st.events, seq_gaps, ring->dropped);
            tl = t; nl = n; tdraw = tcopy = 0;
        }
    }
    return 0;
}
