/* Diagnostic: prints every Screen event that reaches a window on one display (docs/studies/S06).
 *   touch_probe <display-index> <seconds>
 * Creates a plain window (a solid colour) on that display and prints event types and positions. Written for this project. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <screen/screen.h>
#define CHECK(call) do { if ((call) != 0) { perror(#call); exit(1); } } while (0)
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc != 3) { fprintf(stderr, "usage: %s display-index seconds\n", argv[0]); return 2; }
    int di = atoi(argv[1]); double secs = atof(argv[2]);
    screen_context_t ctx; CHECK(screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT));
    int nd = 0; CHECK(screen_get_context_property_iv(ctx, SCREEN_PROPERTY_DISPLAY_COUNT, &nd));
    screen_display_t *disp = calloc(nd, sizeof *disp); CHECK(screen_get_context_property_pv(ctx, SCREEN_PROPERTY_DISPLAYS, (void **)disp));
    int dsz[2]; CHECK(screen_get_display_property_iv(disp[di], SCREEN_PROPERTY_SIZE, dsz));
    printf("display %d size %dx%d\n", di, dsz[0], dsz[1]);
    screen_window_t win; CHECK(screen_create_window(&win, ctx));
    int fmt = SCREEN_FORMAT_RGBA8888, usage = SCREEN_USAGE_WRITE, pos[2] = { 0, 0 };
    CHECK(screen_set_window_property_pv(win, SCREEN_PROPERTY_DISPLAY, (void **)&disp[di]));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &fmt));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_BUFFER_SIZE, dsz));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_SIZE, dsz));
    CHECK(screen_set_window_property_iv(win, SCREEN_PROPERTY_POSITION, pos));
    CHECK(screen_create_window_buffers(win, 1));
    screen_buffer_t buf; CHECK(screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, (void **)&buf));
    uint8_t *p; int stride; CHECK(screen_get_buffer_property_pv(buf, SCREEN_PROPERTY_POINTER, (void **)&p)); CHECK(screen_get_buffer_property_iv(buf, SCREEN_PROPERTY_STRIDE, &stride));
    for (int y = 0; y < dsz[1]; y++) memset(p + (size_t)y * stride, 0x60, (size_t)dsz[0] * 4);
    CHECK(screen_post_window(win, buf, 0, NULL, 0));
    screen_event_t ev; CHECK(screen_create_event(&ev));
    double t0 = now(); unsigned n = 0, shown = 0; int counts[64] = { 0 };
    while (now() - t0 < secs) {
        if (screen_get_event(ctx, ev, 100000000LL) != 0) continue;            /* wait up to 100 ms */
        int type = 0; screen_get_event_property_iv(ev, SCREEN_PROPERTY_TYPE, &type);
        if (type == SCREEN_EVENT_NONE) continue;
        n++; if (type >= 0 && type < 64) counts[type]++;
        if (shown < 40) { int ep[2] = { -1, -1 }; screen_get_event_property_iv(ev, SCREEN_PROPERTY_POSITION, ep); printf("event type %d pos %d,%d\n", type, ep[0], ep[1]); shown++; }
    }
    printf("events received: %u (types:", n); for (int i = 0; i < 64; i++) if (counts[i]) printf(" %d x%d", i, counts[i]); printf(")\n");
    printf("(for reference: MTOUCH_TOUCH=%d MOVE=%d RELEASE=%d POINTER=%d KEYBOARD=%d)\n", SCREEN_EVENT_MTOUCH_TOUCH, SCREEN_EVENT_MTOUCH_MOVE, SCREEN_EVENT_MTOUCH_RELEASE, SCREEN_EVENT_POINTER, SCREEN_EVENT_KEYBOARD);
    screen_destroy_window(win); screen_destroy_context(ctx); return 0;
}
