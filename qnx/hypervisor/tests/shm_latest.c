/* Prints the number of the newest frame in a shared frame region (shm_frame.h), for the host supervisor's watchdog.
 *   shm_latest <region-name>        e.g. QVMSHM-lxfb
 * Exit status 0 and the number on stdout; 1 if the region does not exist or has no frame header yet. Written for this project. */
#include <fcntl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "shm_frame.h"
int main(int argc, char **argv)
{
    if (argc != 2) { fprintf(stderr, "usage: %s region-name\n", argv[0]); return 2; }
    char path[64]; snprintf(path, sizeof path, "/%s", argv[1]);
    int fd = shm_open(path, O_RDONLY, 0); if (fd < 0) return 1;
    struct stat st; if (fstat(fd, &st) != 0 || st.st_size < SHM_CTRL_BYTES + (off_t)sizeof(struct shm_frame_hdr)) return 1;
    uint8_t *b = mmap(NULL, st.st_size, PROT_READ | PROT_NOCACHE, MAP_SHARED, fd, 0);     /* uncached: the guest writes through a device mapping */
    if (b == MAP_FAILED) return 1;
    const struct shm_frame_hdr *h = (const struct shm_frame_hdr *)(b + SHM_CTRL_BYTES);
    if (h->magic != SHM_FRAME_MAGIC) return 1;
    printf("%llu\n", (unsigned long long)h->latest);
    return 0;
}
