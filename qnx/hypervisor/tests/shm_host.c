/* Host side of the shared-memory frame test (docs/studies/S04, step 3). Runs on the QNX host.
 *   shm_host <name> <seconds>
 * Opens the region the hypervisor shows to the host under <name>, waits for the guest's frame header, then reads
 * frames (copying each into a local buffer, as a display process would) and reports frames seen, torn frames,
 * and the copy time. Written for this project. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include "shm_frame.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

int main(int argc, char **argv)
{
    if (argc != 3) { fprintf(stderr, "usage: %s name seconds\n", argv[0]); return 2; }
    char path[64]; snprintf(path, sizeof path, "/%s", argv[1]);
    double secs = atof(argv[2]);
    int fd = -1;
    for (int i = 0; i < 600 && fd < 0; i++) { fd = shm_open(path, O_RDWR, 0); if (fd < 0) usleep(100000); }
    if (fd < 0) { perror("shm_open"); return 1; }
    struct stat st; fstat(fd, &st);
    printf("region %s: %lld bytes\n", path, (long long)st.st_size);
    uint8_t *base = mmap(NULL, st.st_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (base == MAP_FAILED) { perror("mmap"); return 1; }

    /* The control page prefixes the region in the guest's view; find out where the header is in the host's view. */
    struct shm_frame_hdr *hdr = NULL;
    for (int i = 0; i < 600 && !hdr; i++) {
        for (size_t off = 0; off <= SHM_CTRL_BYTES; off += SHM_CTRL_BYTES)
            if (((struct shm_frame_hdr *)(base + off))->magic == SHM_FRAME_MAGIC) { hdr = (struct shm_frame_hdr *)(base + off); printf("header found at offset 0x%zx\n", off); break; }
        if (!hdr) usleep(100000);
    }
    if (!hdr) { printf("no frame header seen\n"); return 1; }
    size_t npix = (size_t)hdr->width * hdr->height;
    uint32_t *slot[2] = { (uint32_t *)(hdr + 1), (uint32_t *)(hdr + 1) + npix }, *copy = malloc(npix * 4);
    printf("frame %ux%u, two slots\n", hdr->width, hdr->height);

    uint64_t last = 0, seen = 0, torn = 0, skipped = 0; double t0 = now(), tcopy = 0, tmax = 0;
    while (now() - t0 < secs) {
        uint64_t n = hdr->latest;
        if (n == 0 || n == last) continue;            /* no new frame */
        __asm__ volatile("dmb ish" ::: "memory");
        double c0 = now();
        memcpy(copy, slot[n & 1], npix * 4);
        double c = now() - c0; tcopy += c; if (c > tmax) tmax = c;
        __asm__ volatile("dmb ish" ::: "memory");
        uint64_t n2 = hdr->latest;
        uint32_t expect = (uint32_t)n * 0x01010101u;
        /* whole and unchanged: the writer has not come back to this slot (latest <= n+1) and the pixels are frame n */
        if (n2 > n + 1 || copy[0] != expect || copy[npix / 2] != expect || copy[npix - 1] != expect) torn++;
        if (last && n > last + 1) skipped += n - last - 1;
        last = n; seen++;
    }
    double dt = now() - t0;
    printf("host: %llu frames read in %.1f s = %.1f fps, torn %llu, frames the guest wrote that were never read %llu, mean copy %.2f ms, longest %.2f ms\n",
           (unsigned long long)seen, dt, seen / dt, (unsigned long long)torn, (unsigned long long)skipped, seen ? 1000 * tcopy / seen : 0.0, 1000 * tmax);
    return 0;
}
