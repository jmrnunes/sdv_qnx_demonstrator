/* Host side of the guest's audio (docs/studies/S11). Written for this project.
 *   audio_sink [region-name]        default QVMSHM-lxaudio
 * Waits for the region the Linux guest creates (tests/shm_audio.h), reads the PCM the guest queues, applies the knob's volume
 * and pipes it to `aplay`, which plays it through io-snd (the host owns the sound hardware; the guest has no audio device).
 * The guest is not safety related, so nothing in the region is trusted: the format, the counters and the volume are checked
 * before every use, and this program never waits for the guest: an empty ring is silence, a corrupt one is dropped.
 * Warning sounds do not pass through here and are not affected by the volume (design: docs/architecture/infotainment_design.md). */
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "../tests/shm_frame.h"
#include "../tests/shm_audio.h"

#define CHUNK 8192                              /* bytes taken from the ring per step, a multiple of every frame size we accept */

static double clk(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static void nap_ms(int ms) { struct timespec t = { ms / 1000, (ms % 1000) * 1000000L }; nanosleep(&t, NULL); }

/* The region object as it is now: its identity (to notice that the guest was restarted and made a new one under the same name)
 * and, if `map` is set, the mapping. PROT_NOCACHE: the guest writes through a device mapping, as for the frames. */
struct region { dev_t dev; ino_t ino; uint8_t *base; size_t size; };

static int open_region(const char *name, struct region *g, int map)
{
    static int said = 0;                                                       /* report a failure once, not every time */
    char path[64]; snprintf(path, sizeof path, "/%s", name);                   /* shm_open wants the leading slash */
    int fd = shm_open(path, O_RDWR, 0); if (fd < 0) return -1;
    struct stat st; size_t need = SHM_CTRL_BYTES + sizeof(struct shm_audio_ring);
    if (fstat(fd, &st) != 0 || (size_t)st.st_size < need) { if (!said) printf("audio_sink: %s is %lld bytes, need %zu\n", name, (long long)st.st_size, need); said = 1; close(fd); return -1; }
    g->dev = st.st_dev; g->ino = st.st_ino;
    if (map) {
        uint8_t *b = mmap(NULL, st.st_size, PROT_READ | PROT_WRITE | PROT_NOCACHE, MAP_SHARED, fd, 0);
        if (b == MAP_FAILED) { if (!said) printf("audio_sink: mmap of %s failed: %s\n", name, strerror(errno)); said = 1; close(fd); return -1; }
        g->base = b; g->size = st.st_size;
    }
    close(fd); return 0;
}

/* Start aplay for the format the guest announced; returns the pipe to write PCM to, or NULL. */
static FILE *open_player(uint32_t rate, uint32_t channels)
{
    char cmd[160];
    snprintf(cmd, sizeof cmd, "aplay -q -t raw -f S16_LE -r %u -c %u --buffer-time=200000 --period-time=40000 -", rate, channels);
    return popen(cmd, "w");
}

int main(int argc, char **argv)
{
    const char *name = argc > 1 ? argv[1] : "QVMSHM-lxaudio";
    setvbuf(stdout, NULL, _IOLBF, 0); signal(SIGPIPE, SIG_IGN);
    struct region g = { 0, 0, NULL, 0 }; struct shm_audio_ring *r = NULL; time_t checked = 0;

    FILE *pl = NULL; uint32_t prate = 0, pch = 0; uint64_t bytes = 0, drops = 0;
    /* A gap is audible when the sound card has played everything written so far and the next data is not there yet. The sink keeps the
     * time at which what it has written will have been played (`done`) and counts a gap when it writes after that time, except right
     * after a pause or at the start (`fresh`), which is not a gap. */
    double done = 0, min_ahead = 1e9, tstat = clk(); int fresh = 1; uint64_t statbytes = 0; uint32_t gaps = 0; uint32_t ch_stat = 2, rate_stat = 44100;
    uint8_t buf[CHUNK];
    for (;;) {
        time_t t = time(NULL);
        if (!r || t != checked) {                      /* once a second: has the guest made a new region (it was restarted)? then map that one */
            checked = t; struct region n = g;
            if (open_region(name, &n, 0) == 0 && (!r || n.dev != g.dev || n.ino != g.ino)) {
                if (r) { munmap(g.base, g.size); r = NULL; }
                if (open_region(name, &g, 1) == 0) { r = (struct shm_audio_ring *)(g.base + SHM_CTRL_BYTES); printf("audio_sink: region %s mapped\n", name); }
            }
        }
        if (!r) { nap_ms(500); continue; }
        if (clk() - tstat >= 10.0) {                   /* one line every 10 s while something is playing: bytes played, gaps so far, least data queued at a write */
            if (statbytes) printf("audio_sink: %.1f s of audio in 10 s, gaps so far %u, least queued %.0f ms\n", statbytes / (2.0 * ch_stat * rate_stat), gaps, min_ahead < 1e8 ? 1000 * min_ahead : 0.0);
            tstat = clk(); statbytes = 0;
        }
        if (r->magic != SHM_AUDIO_MAGIC || r->cap != SHM_AUDIO_CAP) { nap_ms(200); continue; }          /* the guest has not (re)initialised it */
        uint32_t rate = r->rate, ch = r->channels; rate_stat = rate ? rate : 44100; ch_stat = ch ? ch : 2;
        if (rate < 8000 || rate > 96000 || ch < 1 || ch > 2) { nap_ms(200); continue; }                  /* a format we do not play */
        uint64_t head = r->head, tail = r->tail;
        if (!r->playing) { r->tail = head; fresh = 1; nap_ms(20); continue; }                           /* paused: drop whatever is queued */
        uint64_t avail = head - tail;
        if (avail > SHM_AUDIO_CAP) { r->tail = head; drops++; printf("audio_sink: counters out of range, ring dropped (%llu)\n", (unsigned long long)drops); continue; }
        uint32_t frame = 2 * ch; size_t n = avail > CHUNK ? CHUNK : (size_t)avail; n -= n % frame;
        if (n == 0) { nap_ms(5); continue; }
        if (!pl || rate != prate || ch != pch) {                                                         /* (re)start the player when needed */
            if (pl) pclose(pl);
            pl = open_player(rate, ch); prate = rate; pch = ch;
            if (!pl) { printf("audio_sink: cannot start aplay\n"); nap_ms(1000); continue; }
            printf("audio_sink: playing %u Hz, %u channels\n", rate, ch);
        }
        for (size_t i = 0; i < n; i++) buf[i] = r->pcm[(tail + i) % SHM_AUDIO_CAP];                      /* byte reads from the uncached mapping, one pass */
        uint32_t v = r->volume; if (v > 100) v = 100;
        int gain = (int)(v * v * 65536u / 10000u);                                                       /* 0..65536, a squared curve: closer to how loudness is heard than linear */
        int16_t *s = (int16_t *)buf;
        for (size_t i = 0; i < n / 2; i++) s[i] = (int16_t)(((int32_t)s[i] * (int64_t)gain) >> 16);
        double t0 = clk(), ahead = done - t0;
        if (fresh) { fresh = 0; done = t0; ahead = 0; min_ahead = 1e9; }
        else { if (ahead < 0) { gaps++; r->underruns = gaps; printf("audio_sink: gap, the card ran dry %.0f ms before the next data\n", -1000 * ahead); done = t0; ahead = 0; } if (ahead < min_ahead) min_ahead = ahead; }
        done += (double)n / (frame * (double)rate);
        r->tail = tail + n; bytes += n; statbytes += n;
        if (fwrite(buf, 1, n, pl) != n || fflush(pl) != 0) { printf("audio_sink: player closed, restarting it\n"); pclose(pl); pl = NULL; nap_ms(1000); }
    }
}
