/* Native self test (run on the laptop): draws the scenes into PPM files so they can be looked at without the Pi.
 *   selftest cluster out.ppm
 *   selftest info out.ppm [scene 0 to 5, see below] */
#include <stdio.h>
#include <stdlib.h>
#include "cluster_ui.h"
#include "infotainment_ui.h"
int main(int argc, char **argv) {
    if (argc < 3) return 2;
    int infot = argv[1][0] == 'i';
    int w = infot ? 1280 : 1024, h = infot ? 800 : 600;
    uint32_t *px = malloc((size_t)w * h * 4); fb_t f = { px, w, h, w };
    if (infot) {
        /* scene: 0 home, 1 music playing, 2 music scrolled, 3 open-applications list, 4 placeholder application, 5 touch sequence run through info_touch, 6 to 11 attitude */
        int scene = argc > 3 ? atoi(argv[3]) : 0;
        info_state_t s = { .cur = -1, .volume = 0.5, .time_s = 7.3, .touch_x = 640, .touch_y = 300 };
        info_init(); info_bg(&f);
        if (scene == 1 || scene == 2) { s.cur = APP_MUSIC; s.open[APP_MUSIC] = 1; s.playing = 1; s.track = 2; s.level = 1; s.volume = 0.85; s.hazard_on = 1; if (scene == 2) s.scroll = 300; }
        if (scene == 3) { s.open[APP_MUSIC] = s.open[APP_ATTITUDE] = s.open[APP_CLIMATE] = 1; s.cur = APP_ATTITUDE; s.switcher = 1; s.volume = 0.15; }
        if (scene == 4) { s.cur = APP_ATTITUDE; s.open[APP_ATTITUDE] = 1; s.volume = 0.6; }
        if (scene >= 6 && scene <= 11) {                                    /* the attitude application: 6 aircraft mode calm, 7 yellow, 8 red, 9 raw calm, 10 raw yellow, 11 raw red */
            s.cur = APP_ATTITUDE; s.open[APP_ATTITUDE] = 1; s.att.mode = scene >= 9; s.att.heading = 247; s.att.a_lat = 0.18; s.att.a_long = -0.12;
            int lv = (scene - 6) % 3;
            s.att.pitch = lv == 0 ? 7.5 : lv == 1 ? 33 : -22; s.att.roll = lv == 0 ? -12.4 : lv == 1 ? -36 : 47;
        }
        if (scene == 12) {                                   /* open the attitude application from the bar, switch to raw mode and back */
            info_touch(&s, in_slot_x(APP_ATTITUDE) + 50, BAR_Y + 40, INF_DOWN); info_touch(&s, in_slot_x(APP_ATTITUDE) + 50, BAR_Y + 40, INF_UP);
            fprintf(stderr, "attitude opened: cur %d mode %d\n", s.cur, s.att.mode);
            info_touch(&s, ATT_TOG_X + ATT_TOG_W - 20, ATT_TOG_Y + 20, INF_DOWN); info_touch(&s, ATT_TOG_X + ATT_TOG_W - 20, ATT_TOG_Y + 20, INF_UP);
            fprintf(stderr, "right half touched: mode %d\n", s.att.mode);
            info_touch(&s, ATT_TOG_X + 20, ATT_TOG_Y + 20, INF_DOWN); info_touch(&s, ATT_TOG_X + 20, ATT_TOG_Y + 20, INF_UP);
            fprintf(stderr, "left half touched: mode %d\n", s.att.mode);
        }
        if (scene == 5) {                                    /* touches only: open music, scroll the list, tap a track, turn the knob, press hazard */
            info_touch(&s, in_slot_x(APP_MUSIC) + 50, BAR_Y + 40, INF_DOWN); info_touch(&s, in_slot_x(APP_MUSIC) + 50, BAR_Y + 40, INF_UP);
            info_touch(&s, 300, 500, INF_DOWN); for (int y = 500; y > 250; y -= 25) info_touch(&s, 300, y, INF_MOVE); info_touch(&s, 300, 250, INF_UP);   /* drag: scrolls, selects nothing */
            fprintf(stderr, "after drag: scroll %.0f track %d playing %d\n", s.scroll, s.track, s.playing);
            info_touch(&s, 300, 200, INF_DOWN); info_touch(&s, 300, 200, INF_UP);                                                                      /* tap */
            fprintf(stderr, "after tap: track %d playing %d\n", s.track, s.playing);
            info_touch(&s, 60, 78 - 40, INF_DOWN); info_touch(&s, 60 + 40, 78, INF_MOVE); info_touch(&s, 60 + 40, 78, INF_UP);                    /* knob: top, then right */
            fprintf(stderr, "after knob: volume %.2f\n", s.volume);
            info_touch(&s, 60, 700, INF_DOWN); info_touch(&s, 60, 700, INF_UP); s.level = 1;
            fprintf(stderr, "after hazard press: on %d\n", s.hazard_on);
            info_touch(&s, in_slot_x(APP_CLIMATE) + 50, BAR_Y + 40, INF_DOWN); info_touch(&s, in_slot_x(APP_CLIMATE) + 50, BAR_Y + 40, INF_UP);
            info_touch(&s, 60, COL_ICON_Y[2], INF_DOWN); info_touch(&s, 60, COL_ICON_Y[2], INF_UP);
            fprintf(stderr, "after open-apps press: switcher %d cur %d open music %d climate %d\n", s.switcher, s.cur, s.open[APP_MUSIC], s.open[APP_CLIMATE]);
            info_touch(&s, 60, COL_ICON_Y[1], INF_DOWN); info_touch(&s, 60, COL_ICON_Y[1], INF_UP);
            fprintf(stderr, "after back: switcher %d cur %d\n", s.switcher, s.cur);
            info_touch(&s, 60, COL_ICON_Y[1], INF_DOWN); info_touch(&s, 60, COL_ICON_Y[1], INF_UP);
            fprintf(stderr, "after back again: cur %d\n", s.cur);
            s.cur = APP_MUSIC;
        }
        info_dyn(&f, &s);
    }
    else {
        cluster_state_t s = { .speed_kmh = 87, .rpm = 3200, .battery_pct = 64, .range_km = 345, .soc_temp_c = 64.7, .gear = 'D', .abs_on = 0, .obstacle_on = 1, .fault_on = 0,
                              .brake_on = 1, .battery_warn = 0, .link_ok = 1, .low_beam_on = 1, .high_beam_on = 1, .turn_left = 1, .turn_right = 0, .message = "OBSTACLE AHEAD", .frame = 1234, .trip_km = 12.3 };
        cluster_fonts_init(); cluster_bg(&f); cluster_dyn(&f, &s);
    }
    FILE *o = fopen(argv[2], "wb"); fprintf(o, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; i++) { uint32_t p = px[i]; fputc((p >> 16) & 255, o); fputc((p >> 8) & 255, o); fputc(p & 255, o); }       /* 0xAARRGGBB */
    fclose(o); return 0;
}
