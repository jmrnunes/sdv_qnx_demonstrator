/* Guest side of the audio path (docs/studies/S11). Written for this project.
 * Reads a 16-bit PCM WAV file into memory and, in its own thread, writes it into the shared audio ring (tests/shm_audio.h) for
 * the host's audio_sink to play. The UI tells it what the music app and the knob say with lx_audio_set(). While not playing,
 * the thread writes nothing. While playing it keeps about 90 ms queued: the host consumes at the rate of the sound card, so the
 * ring never needs a clock of its own, and pause, stop and volume take effect within that time. The track loops at its end.
 * Writes to the ring go in blocks of 64 bytes at 64-byte positions, like the frame copy: the region is device memory in the guest. */
#ifndef LX_AUDIO_H
#define LX_AUDIO_H
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../tests/shm_audio.h"

#define LXA_BLOCK 4096                      /* bytes written per step, a multiple of 64 */
#define LXA_AHEAD 16384                     /* bytes kept queued ahead of the host (about 93 ms at 44.1 kHz stereo) */

typedef struct {
    struct shm_audio_ring *ring;
    uint8_t *pcm; size_t pcm_bytes, pos;    /* the track and where the next block comes from */
    volatile int playing, volume, track;    /* from the UI: set by lx_audio_set(), read by the thread */
    int cur_track;
} lx_audio_t;

static lx_audio_t LXA;

/* Read a RIFF/WAVE file with 16-bit PCM into memory. Returns 0 on success. */
static int lxa_load_wav(const char *path, uint32_t *rate, uint32_t *ch)
{
    FILE *f = fopen(path, "rb"); if (!f) return -1;
    uint8_t h[12]; if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) { fclose(f); return -2; }
    int fmt_ok = 0;
    for (;;) {                                                       /* walk the chunks until "data" */
        uint8_t c[8]; if (fread(c, 1, 8, f) != 8) { fclose(f); return -3; }
        uint32_t len = c[4] | c[5] << 8 | c[6] << 16 | (uint32_t)c[7] << 24;
        if (!memcmp(c, "fmt ", 4) && len >= 16) {
            uint8_t b[16]; if (fread(b, 1, 16, f) != 16) { fclose(f); return -3; }
            uint16_t tag = b[0] | b[1] << 8, nch = b[2] | b[3] << 8, bits = b[14] | b[15] << 8;
            *rate = b[4] | b[5] << 8 | b[6] << 16 | (uint32_t)b[7] << 24; *ch = nch;
            fmt_ok = tag == 1 && bits == 16 && nch >= 1 && nch <= 2;
            fseek(f, (long)(len - 16 + (len & 1)), SEEK_CUR);
        } else if (!memcmp(c, "data", 4)) {
            if (!fmt_ok) { fclose(f); return -4; }
            LXA.pcm = malloc(len); if (!LXA.pcm) { fclose(f); return -5; }
            LXA.pcm_bytes = fread(LXA.pcm, 1, len, f); fclose(f);
            LXA.pcm_bytes -= LXA.pcm_bytes % (2 * *ch);
            return LXA.pcm_bytes ? 0 : -6;
        } else fseek(f, (long)(len + (len & 1)), SEEK_CUR);
    }
}

static void *lxa_thread(void *arg)
{
    (void)arg; struct shm_audio_ring *r = LXA.ring;
    for (;;) {
        r->volume = (uint32_t)LXA.volume; r->playing = (uint32_t)LXA.playing;
        if (LXA.track != LXA.cur_track) { LXA.cur_track = LXA.track; LXA.pos = 0; }     /* one track for now: a new selection starts it again */
        if (LXA.playing && r->head - r->tail <= LXA_AHEAD) {
            uint8_t blk[LXA_BLOCK];
            for (size_t i = 0; i < LXA_BLOCK; ) {                    /* take LXA_BLOCK bytes, looping at the end of the track */
                size_t n = LXA.pcm_bytes - LXA.pos; if (n > LXA_BLOCK - i) n = LXA_BLOCK - i;
                memcpy(blk + i, LXA.pcm + LXA.pos, n); i += n; LXA.pos += n;
                if (LXA.pos >= LXA.pcm_bytes) LXA.pos = 0;
            }
            uint64_t head = r->head;
            for (size_t o = 0; o < LXA_BLOCK; o += 64) memcpy(&r->pcm[(head + o) % SHM_AUDIO_CAP], blk + o, 64);
            __sync_synchronize(); r->head = head + LXA_BLOCK;        /* published only after the data is in */
            continue;
        }
        struct timespec ts = { 0, 5 * 1000000L }; nanosleep(&ts, NULL);
    }
    return NULL;
}

/* `ring` is the mapped region (after its control page). Returns 0 if the track was loaded and the thread started. */
static int lx_audio_start(struct shm_audio_ring *ring, const char *wav)
{
    uint32_t rate = 0, ch = 0; int e = lxa_load_wav(wav, &rate, &ch);
    if (e) { printf("lx_audio: cannot load %s (%d)\n", wav, e); return e; }
    LXA.ring = ring; ring->head = 0; ring->tail = 0; ring->playing = 0; ring->volume = 0; ring->underruns = 0;
    ring->rate = rate; ring->channels = ch; ring->cap = SHM_AUDIO_CAP; __sync_synchronize(); ring->magic = SHM_AUDIO_MAGIC;
    LXA.volume = 50; LXA.track = LXA.cur_track = 0;
    pthread_t t; if (pthread_create(&t, NULL, lxa_thread, NULL)) { printf("lx_audio: no thread\n"); return -7; }
    printf("lx_audio: %s, %u Hz, %u channels, %zu bytes\n", wav, rate, ch, LXA.pcm_bytes);
    return 0;
}

/* From the UI loop, every frame: the music app's state and the knob (0..1). */
static void lx_audio_set(int playing, double volume, int track)
{
    LXA.volume = volume < 0 ? 0 : volume > 1 ? 100 : (int)(volume * 100 + 0.5);
    LXA.track = track; LXA.playing = playing;
}
#endif
