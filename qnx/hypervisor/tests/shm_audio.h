/* Audio from the Linux guest to the QNX host, through a shared region. Written for this project (docs/studies/S11).
 * The region is: [control page 4 KB][this header][PCM ring]. The guest creates the region, decodes or reads the audio and
 * writes 16-bit PCM into the ring; the host (audio_sink) reads it, applies the volume and plays it through io-snd.
 * One writer per field: the guest writes magic, format, `head`, `playing` and `volume`; the host writes `tail` and the
 * counters. `head` and `tail` count bytes since the start and are never reset, the position in the ring is count % cap.
 * The host treats everything in this region as untrusted (the guest is not safety related): it checks every value
 * before it uses it and never waits for the guest. */
#ifndef SHM_AUDIO_H
#define SHM_AUDIO_H
#include <stdint.h>

#define SHM_AUDIO_MAGIC 0x31445541534d4851ULL   /* "QHSMAUD1" */
#define SHM_AUDIO_CAP   (256 * 1024)            /* ring size in bytes, a power of two: 1.5 s of 44.1 kHz stereo 16-bit */

struct shm_audio_ring {
    uint64_t magic;
    uint32_t rate, channels;       /* guest: sample rate in Hz and channel count (16-bit samples, little endian) */
    uint32_t cap;                  /* guest: SHM_AUDIO_CAP */
    volatile uint32_t playing;     /* guest: 1 while the music app plays; 0 makes the host drop what is queued and stay silent */
    volatile uint32_t volume;      /* guest: the knob, 0..100; the host applies it to the infotainment stream only */
    uint32_t pad0;
    volatile uint64_t head;        /* guest: bytes written */
    volatile uint64_t tail;        /* host: bytes read (or dropped) */
    volatile uint32_t underruns;   /* host: audible gaps counted so far (the sound card ran dry before the next data came) */
    uint32_t pad1[19];             /* the PCM starts at 128 bytes */
    uint8_t pcm[SHM_AUDIO_CAP];
};
#endif
