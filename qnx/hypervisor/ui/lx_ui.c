/* Infotainment for the Linux guest (docs/studies/S06, layout in S09 and docs/architecture/infotainment_design.md). Runs inside the guest (static aarch64 Linux program).
 *   lx_ui <factory-paddr-hex> <frames-name> <touch-name> <seconds (0 = forever)> <fps> [copy: u64|memcpy [full|changed [verify]]]
 * Creates two shared regions through the shmem vdev's factory page (MMIO, /dev/mem): one for frames (layout in
 * tests/shm_frame.h, 1280 x 800, two slots) and one for touch events (tests/shm_touch.h). Draws infotainment_ui.h (a static background once,
 * then the changing parts every frame) into ordinary memory, copies the frame into the shared slot, publishes it, and reads touch events the host forwards.
 * The copy into the shared region goes through a /dev/mem mapping, which the kernel maps as device memory: `u64` copies
 * with plain 64-bit stores, `memcpy` uses the C library (this is risk R2's bulk-access question). Only what changed since the slot
 * was last written is copied (copy_changed), unless `full` is given: the copy through the mapping is the slowest step (S06, S09). */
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
#include "lx_audio.h"

#define W 1280
#define H 800
_Static_assert((int)TOUCH_DOWN == (int)INF_DOWN && (int)TOUCH_MOVE == (int)INF_MOVE && (int)TOUCH_UP == (int)INF_UP, "touch states of the ring and of the UI must match");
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

/* Copy to `dst` (a slot in the shared region) only what differs from `shadow` (a local copy of what that slot holds), row by row.
 * In each row the differing stretch is widened to whole 64-byte units, so every access to the shared region keeps the alignment
 * of the whole-frame copy (device memory faults on unaligned accesses). `shadow` is updated. Returns the number of bytes copied. */
static size_t copy_changed(uint8_t *dst, uint8_t *shadow, const uint8_t *src, size_t row_bytes, int rows, int use_memcpy)
{
    size_t total = 0, n = row_bytes / 8;                     /* row_bytes is a multiple of 64 */
    for (int y = 0; y < rows; y++) {
        size_t o = (size_t)y * row_bytes, a = 0, b = n;
        const uint64_t *s = (const uint64_t *)(src + o), *h = (const uint64_t *)(shadow + o);
        while (a < n && s[a] == h[a]) a++;
        if (a == n) continue;                                  /* the row is unchanged */
        while (s[b - 1] == h[b - 1]) b--;
        a &= ~(size_t)7; b = (b + 7) & ~(size_t)7;             /* units of 8 words = 64 bytes */
        copy_out(dst + o + a * 8, src + o + a * 8, (b - a) * 8, use_memcpy);
        memcpy(shadow + o + a * 8, src + o + a * 8, (b - a) * 8);
        total += (b - a) * 8;
    }
    return total;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc < 6) { fprintf(stderr, "usage: %s factory-hex frames-name touch-name seconds fps [u64|memcpy]\n", argv[0]); return 2; }
    uint64_t fpa = strtoull(argv[1], NULL, 16); double secs = atof(argv[4]), fps = atof(argv[5]);
    int use_memcpy = argc > 6 && strcmp(argv[6], "memcpy") == 0, delta = !(argc > 7 && strcmp(argv[7], "full") == 0), verify = argc > 8 && strcmp(argv[8], "verify") == 0;
    unsigned long verified = 0, mismatches = 0; uint8_t *check = verify ? aligned_alloc(64, (size_t)W * H * 4) : NULL;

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
    /* optional audio (S11): the WAV file named by the environment variable LX_WAV; the audio ring is created only if it is set and loads */
    const char *wav = getenv("LX_WAV"); int have_audio = 0, autoplay = getenv("LX_AUTOPLAY") != NULL;      /* LX_AUTOPLAY: test aid, plays without the play button */
    if (wav) {
        uint8_t *ar = make_region(memfd, fac, "lxaudio", sizeof(struct shm_audio_ring));
        have_audio = lx_audio_start((struct shm_audio_ring *)(ar + SHM_CTRL_BYTES), wav) == 0;
    }
    uint8_t *slot[2] = { (uint8_t *)(hdr + 1), (uint8_t *)(hdr + 1) + pixb };
    hdr->width = W; hdr->height = H; hdr->latest = 0; hdr->magic = SHM_FRAME_MAGIC;
    ring->head = 0; ring->tail = 0; ring->dropped = 0; ring->cap = SHM_TOUCH_CAP; ring->magic = SHM_TOUCH_MAGIC;
    printf("lx_ui: frames %dx%d at %.0f fps, copy %s%s; touch ring at %p, magic read back 0x%llx\n", W, H, fps, use_memcpy ? "memcpy" : "u64", delta ? ", changed parts only" : ", whole frame", (void *)ring, (unsigned long long)ring->magic);

    uint32_t *back = aligned_alloc(64, pixb), *bg = aligned_alloc(64, pixb);
    uint8_t *shadow[2] = { aligned_alloc(64, pixb), aligned_alloc(64, pixb) }; int shadow_ok[2] = { 0, 0 };     /* what each slot holds; not trusted until it has been written in full once */
    size_t copied = 0; fb_t f = { back, W, H, W }, fbg = { bg, W, H, W };
    info_init(); info_bg(&fbg);
    info_state_t st = { .cur = -1, .volume = 0.5 };
    uint32_t last_seq = 0, seq_gaps = 0;
    double t0 = now(), tl = t0, next = t0, tdraw = 0, tcopy = 0, tprev = t0; uint64_t n = 0, nl = 0;
    while (secs <= 0 || now() - t0 < secs) {
        /* touch: parse every event the host queued */
        while (ring->tail != ring->head) {
            const volatile struct touch_event *src = &ring->ev[ring->tail % SHM_TOUCH_CAP];
            struct touch_event e = { src->seq, src->x, src->y, src->state };        /* field by field: no wide load from device memory */
            __sync_synchronize(); ring->tail = ring->tail + 1;
            if (last_seq && e.seq != last_seq + 1) seq_gaps++;
            last_seq = e.seq; st.events++;
            info_touch(&st, e.x, e.y, e.state);                          /* TOUCH_DOWN, MOVE and UP have the values of INF_DOWN, MOVE and UP */
        }
        ring->magic = SHM_TOUCH_MAGIC; ring->cap = SHM_TOUCH_CAP;      /* again every frame, so a reader that opens late (or sees an old copy) finds it */
        st.dropped = ring->dropped;
        if (have_audio) lx_audio_set(autoplay || st.playing, st.volume, st.track);       /* the music app and the knob drive the audio thread */
        double d0 = now(); info_tick(&st, d0 - t0, d0 - tprev); tprev = d0;
        memcpy(back, bg, pixb); info_dyn(&f, &st); tdraw += now() - d0;
        n++;
        double c0 = now(); int sl = n & 1;
        if (delta && shadow_ok[sl]) copied += copy_changed(slot[sl], shadow[sl], (const uint8_t *)back, (size_t)W * 4, H, use_memcpy);
        else { copy_out(slot[sl], (const uint8_t *)back, pixb, use_memcpy); memcpy(shadow[sl], back, pixb); shadow_ok[sl] = 1; copied += pixb; }
        tcopy += now() - c0;
        if (verify && n % 50 == 0) {                         /* test aid: read the slot back (slow, from device memory) and compare it with the frame just drawn */
            memcpy(check, slot[sl], pixb); verified++;
            if (memcmp(check, back, pixb) != 0) { mismatches++; printf("lx_ui: VERIFY frame %llu: the slot differs from the frame\n", (unsigned long long)n); }
        }
        __sync_synchronize(); hdr->latest = n;
        double t = now();
        if (fps > 0) { next += 1.0 / fps; double w = next - t; if (w > 0) { struct timespec ts = { (time_t)w, (long)((w - (time_t)w) * 1e9) }; nanosleep(&ts, NULL); } else next = t; }
        t = now();
        if (t - tl >= 2.0) {
            printf("lx_ui: %.1f fps, draw %.1f ms, copy %.1f ms (%.0f%% of the frame), touch events parsed %llu, sequence gaps %u, host dropped %u\n",
                   (n - nl) / (t - tl), 1000 * tdraw / (n - nl), 1000 * tcopy / (n - nl), 100.0 * copied / ((double)pixb * (n - nl)), (unsigned long long)st.events, seq_gaps, ring->dropped);
            if (verify) printf("lx_ui: verified %lu frames, %lu mismatches\n", verified, mismatches);
            tl = t; nl = n; tdraw = tcopy = 0; copied = 0;
        }
    }
    return 0;
}
