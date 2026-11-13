/* Crude instrument cluster for the QNX host (docs/studies/S06): draws cluster_ui.h in a Screen window with random data.
 *   cluster_app <display-index> <seconds>        (display index as Screen lists it: 0 = 10.1 inch, 1 = 7 inch)
 * The data is a random walk, not a vehicle: speed eases towards random targets, the battery drains, the gear and the
 * warning lights change now and then, the turn signals blink. Prints the frame rate and the render time every 2 s. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <screen/screen.h>
#include "cluster_ui.h"

#define W 1024
#define H 600
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static double rnd(unsigned *seed) { return rand_r(seed) / (double)RAND_MAX; }
#define CHECK(call) do { if ((call) != 0) { perror(#call); exit(1); } } while (0)

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc != 3) { fprintf(stderr, "usage: %s display-index seconds\n", argv[0]); return 2; }
    int di = atoi(argv[1]); double secs = atof(argv[2]);

    screen_context_t ctx; CHECK(screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT));
    int nd = 0; CHECK(screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &nd));
    if (di < 0 || di >= nd) { fprintf(stderr, "display %d: Screen has %d\n", di, nd); return 1; }
    screen_display_t *disp = calloc(nd, sizeof *disp);
    CHECK(screen_get_context_property_pv(ctx, SCREEN_PROPERTY_DISPLAYS, (void **)disp));
    screen_window_t win; CHECK(screen_create_window(&win, ctx));
    int fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_WRITE, size[2] = { W, H }, pos[2] = { 0, 0 };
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

    unsigned seed = 12345; cluster_state_t s = { 0, 90, 'P', 0, 0, 1, 0, 0, 0, 0 };
    double target = 0, t0 = now(), tprev = t0, tnext = t0, tgear = t0 + 3, tlight = t0 + 2, trender = 0, tpost = 0, tl = t0; int b = 0, nf = 0;
    uint32_t *back = malloc((size_t)W * H * 4);                         /* draw here, then copy: Screen's buffer is slow to read */
    while (now() - t0 < secs) {
        double t = now(), dt = t - tprev; tprev = t;
        if (t > tgear) { const char g[4] = { 'P', 'R', 'N', 'D' }; s.gear = g[(int)(rnd(&seed) * 4) % 4]; if (rnd(&seed) < 0.7) s.gear = 'D'; tgear = t + 2 + 4 * rnd(&seed); }
        if (t > tlight) { s.abs_on = rnd(&seed) < 0.3; s.brake_on = rnd(&seed) < 0.3; s.link_ok = rnd(&seed) < 0.85; tlight = t + 1 + 3 * rnd(&seed); }
        if (t > tnext) { target = s.gear == 'D' ? 140 * rnd(&seed) : 0; tnext = t + 2 + 3 * rnd(&seed); }
        s.speed_kmh += (target - s.speed_kmh) * (1 - exp(-dt * 0.8));      /* ease towards the target */
        s.battery_pct -= dt * 0.15; if (s.battery_pct < 5) s.battery_pct = 100;
        s.km += s.speed_kmh / 3600.0 * dt;
        int blink = ((int)((t - t0) * 3)) % 2;
        s.turn_left = blink && fmod(t - t0, 14) < 5; s.turn_right = blink && fmod(t - t0, 14) > 8 && fmod(t - t0, 14) < 13;
        s.frame++;

        double r0 = now(); fb_t f = { back, W, H, W }; cluster_draw(&f, &s); trender += now() - r0;
        double p0 = now();
        for (int y = 0; y < H; y++) memcpy(ptr[b] + (size_t)y * stride[b], back + (size_t)y * W, W * 4);
        CHECK(screen_post_window(win, bufs[b], 0, NULL, 0)); b ^= 1; tpost += now() - p0; nf++;
        if (t - tl >= 2.0) { printf("cluster %.1f fps, render %.2f ms, copy and post %.2f ms, speed %.0f, gear %c\n", nf / (t - tl), 1000 * trender / nf, 1000 * tpost / nf, s.speed_kmh, s.gear); tl = t; nf = 0; trender = tpost = 0; }
    }
    screen_destroy_window(win); screen_destroy_context(ctx);
    return 0;
}
