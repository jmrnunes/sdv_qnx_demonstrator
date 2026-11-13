/* Native self test (run on the laptop): draws the scenes into PPM files so they can be looked at without the Pi.
 *   selftest cluster|info out.ppm */
#include <stdio.h>
#include <stdlib.h>
#include "cluster_ui.h"
#include "infotainment_ui.h"
int main(int argc, char **argv) {
    if (argc != 3) return 2;
    int infot = argv[1][0] == 'i';
    int w = infot ? 1280 : 1024, h = infot ? 800 : 600;
    uint32_t *px = malloc((size_t)w * h * 4); fb_t f = { px, w, h, w };
    if (infot) { info_state_t s = { .frame = 1234, .uptime_s = 98, .touch_x = 640, .touch_y = 300, .touch_down = 1, .events = 42, .selected = 2, .volume = 0.6 }; info_draw(&f, &s); }
    else { cluster_state_t s = { 87, 64, 'D', 0, 1, 1, 1, 0, 1234, 12.3 }; cluster_draw(&f, &s); }
    FILE *o = fopen(argv[2], "wb"); fprintf(o, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) { uint32_t p = px[i]; fputc(p & 255, o); fputc((p >> 8) & 255, o); fputc((p >> 16) & 255, o); }
    fclose(o); return 0;
}
