/* Host side of the display test (docs/studies/S04, step 3): shows the frames a guest writes into the shared
 * region in a Screen window on one display.
 *   shm_show <name> <display-index> <seconds>        (display index as Screen lists it: 0, 1)
 * Opens the region (see shm_host.c for the layout), makes a window the size of the frames on that display, and
 * each time the guest publishes a new frame copies it into a window buffer and posts it. Two window buffers are
 * used alternately. Prints the frame rate shown and the copy and post times every 2 s. If no new frame arrives for
 * STALE_S seconds (the guest is gone or hung) the window shows an "unavailable" picture (dark red with a white cross)
 * instead of the last frame, and the viewer says so with the wall-clock time; it goes back to frames when they resume. Written for this project; the Screen
 * calls follow <screen/screen.h> of the SDP and the S03 spike tool showimg. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <screen/screen.h>
#include "shm_frame.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
#define STALE_S 0.5
static double wall(void) { struct timespec t; clock_gettime(CLOCK_REALTIME, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
#define CHECK(call) do { if ((call) != 0) { perror(#call); exit(1); } } while (0)

/* Open the region by name and find the frame header; tries <tries> times, 100 ms apart. 0 = ok.
 * (A guest that is killed and started again may create a new region object under the same name, so the viewer
 * opens it again by name when frames stop; see main.) */
static int map_region(const char *path, int tries, uint8_t **base, size_t *size, struct shm_frame_hdr **hdr)
{
    for (int i = 0; i < tries; i++) {
        int fd = shm_open(path, O_RDWR, 0);
        if (fd >= 0) {
            struct stat st;
            if (fstat(fd, &st) == 0 && st.st_size > SHM_CTRL_BYTES + (off_t)sizeof(struct shm_frame_hdr)) {
                uint8_t *b = mmap(NULL, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
                if (b != MAP_FAILED) {
                    struct shm_frame_hdr *hd = (struct shm_frame_hdr *)(b + SHM_CTRL_BYTES);
                    if (hd->magic == SHM_FRAME_MAGIC && hd->latest > 0) { close(fd); *base = b; *size = st.st_size; *hdr = hd; return 0; }
                    munmap(b, st.st_size);
                }
            }
            close(fd);
        }
        usleep(100000);
    }
    return -1;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);                  /* lines appear in a redirected log as they are printed */
    if (argc != 4) { fprintf(stderr, "usage: %s name display-index seconds\n", argv[0]); return 2; }
    char path[64]; snprintf(path, sizeof path, "/%s", argv[1]);
    int di = atoi(argv[2]); double secs = atof(argv[3]);

    uint8_t *base; size_t rsize; struct shm_frame_hdr *hdr;
    if (map_region(path, 600, &base, &rsize, &hdr) != 0) { printf("no region or no frame header seen\n"); return 1; }
    int w = hdr->width, h = hdr->height; size_t npix = (size_t)w * h;
    uint32_t *slot[2] = { (uint32_t *)(hdr + 1), (uint32_t *)(hdr + 1) + npix };
    printf("region %s, frames %dx%d, display %d\n", path, w, h, di);

    screen_context_t ctx; CHECK(screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT));
    int nd = 0; CHECK(screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &nd));
    if (di < 0 || di >= nd) { fprintf(stderr, "display %d: Screen has %d\n", di, nd); return 1; }
    screen_display_t *disp = calloc(nd, sizeof *disp);
    CHECK(screen_get_context_property_pv(ctx, SCREEN_PROPERTY_DISPLAYS, (void **)disp));

    screen_window_t win; CHECK(screen_create_window(&win, ctx));
    int fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_WRITE, size[2] = { w, h }, pos[2] = { 0, 0 };
    CHECK(screen_set_window_property_pv(win, SCREEN_PROPERTY_DISPLAY, (void **)&disp[di]));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &fmt));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, size));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, size));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_POSITION, pos));
    CHECK(screen_create_window_buffers(win, 2));
    screen_buffer_t bufs[2]; CHECK(screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)bufs));
    uint8_t *ptr[2]; int stride[2];
    for (int i = 0; i < 2; i++) {
        CHECK(screen_get_buffer_property_pv(bufs[i], SCREEN_PROPERTY_POINTER, (void **)&ptr[i]));
        CHECK(screen_get_buffer_property_iv(bufs[i], SCREEN_PROPERTY_STRIDE, &stride[i]));
    }

    double tnew = now(), treopen = 0; int stale = 0;
    uint64_t last = 0, shown = 0, skipped = 0, shown2 = 0; double t0 = now(), tl = t0, tcopy = 0, tcopy2 = 0, tmax = 0, tpost = 0, tpost2 = 0, tpmax = 0; int b = 0;
    while (now() - t0 < secs) {
        uint64_t n = hdr->latest;
        if (n == 0 || n == last) {
            if (!stale && now() - tnew > STALE_S) {   /* no new frame: show the unavailable picture */
                stale = 1;
                for (int y = 0; y < h; y++) {
                    uint32_t *row = (uint32_t *)(ptr[b] + (size_t)y * stride[b]);
                    for (int x = 0; x < w; x++) row[x] = 0xff400000;
                    int d = (int)((long)y * w / h);                  /* the two diagonals, 8 pixels wide */
                    for (int k = -4; k < 4; k++) { if (d + k >= 0 && d + k < w) row[d + k] = 0xffffffff; if (w - 1 - d + k >= 0 && w - 1 - d + k < w) row[w - 1 - d + k] = 0xffffffff; }
                }
                CHECK(screen_post_window(win, bufs[b], 0, NULL, 0)); b ^= 1;
                printf("wall %.3f: no new frame for %.0f ms, showing the unavailable picture\n", wall(), 1000 * (now() - tnew));
            }
            if (stale && now() - treopen > 0.5) {     /* try the name again: a restarted guest has a new region */
                treopen = now();
                uint8_t *nb; size_t ns; struct shm_frame_hdr *nh;
                /* accept only a region whose frame number differs from the last one seen, so a dead guest's old region is not taken for a new one */
                if (map_region(path, 1, &nb, &ns, &nh) == 0 && nh->width == (uint32_t)w && nh->height == (uint32_t)h && nh->latest != last) {
                    munmap(base, rsize); base = nb; rsize = ns; hdr = nh;
                    slot[0] = (uint32_t *)(hdr + 1); slot[1] = slot[0] + npix; last = 0;
                    printf("wall %.3f: region opened again by name\n", wall());
                }
            }
            usleep(1000); continue;
        }
        if (stale) { stale = 0; printf("wall %.3f: frames again (frame number %llu)\n", wall(), (unsigned long long)n); }
        tnew = now();
        double c0 = now();
        for (int y = 0; y < h; y++) memcpy(ptr[b] + (size_t)y * stride[b], slot[n & 1] + (size_t)y * w, (size_t)w * 4);
        double c = now() - c0; tcopy += c; tcopy2 += c; if (c > tmax) tmax = c;
        double p0 = now();
        CHECK(screen_post_window(win, bufs[b], 0, NULL, 0));
        double pt = now() - p0; tpost += pt; tpost2 += pt; if (pt > tpmax) tpmax = pt;
        b ^= 1;
        if (last && n > last + 1) skipped += n - last - 1;
        last = n; shown++; shown2++;
        double t = now();
        if (t - tl >= 2.0) { printf("showing %.1f fps, mean copy %.2f ms, mean post %.2f ms, frames skipped so far %llu\n", shown2 / (t - tl), 1000 * tcopy2 / shown2, 1000 * tpost2 / shown2, (unsigned long long)skipped); tl = t; shown2 = 0; tcopy2 = 0; tpost2 = 0; }
    }
    printf("shown %llu frames in %.1f s = %.1f fps, skipped %llu, mean copy %.2f ms (longest %.2f), mean post %.2f ms (longest %.2f)\n", (unsigned long long)shown, now() - t0, shown / (now() - t0), (unsigned long long)skipped, shown ? 1000 * tcopy / shown : 0.0, 1000 * tmax, shown ? 1000 * tpost / shown : 0.0, 1000 * tpmax);
    screen_destroy_window(win); screen_destroy_context(ctx);
    return 0;
}
