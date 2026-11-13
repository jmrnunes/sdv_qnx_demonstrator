/* The crude instrument cluster scene (1024 x 600): a speed gauge, a battery bar, the gear, warning lights and turn signals.
 * Pure drawing: the data comes in as a struct. Written for this project (docs/studies/S06). */
#ifndef CLUSTER_UI_H
#define CLUSTER_UI_H
#include <stdio.h>
#include "ui_draw.h"

typedef struct {
    double speed_kmh;      /* 0 to 140 */
    double battery_pct;    /* 0 to 100 */
    char gear;             /* 'P' 'R' 'N' 'D' */
    int abs_on, brake_on, link_ok;
    int turn_left, turn_right;     /* already blinking: 1 = lit now */
    unsigned long frame;
    double km;
} cluster_state_t;

#define CL_BG      RGB(12, 14, 20)
#define CL_DIM     RGB(50, 56, 70)
#define CL_TEXT    RGB(230, 235, 245)
#define CL_GREEN   RGB(60, 220, 120)
#define CL_AMBER   RGB(255, 180, 40)
#define CL_RED     RGB(240, 60, 60)

static inline void cluster_draw(fb_t *f, const cluster_state_t *s) {
    char buf[64];
    fb_clear(f, CL_BG);
    fb_rect(f, 0, 0, f->w, 44, RGB(24, 28, 40));
    fb_text(f, 16, 10, 3, CL_TEXT, "CLUSTER");
    snprintf(buf, sizeof buf, "RANDOM DATA   FRAME %lu", s->frame);
    fb_text(f, f->w - 16 - text_width(2, buf), 15, 2, CL_DIM, buf);

    /* speed gauge: 270 degrees from the lower left, over the top, to the lower right */
    int cx = 300, cy = 330, r = 215;
    double sweep0 = 135, sweep = 270, vmax = 140;
    fb_arc(f, cx, cy, r, sweep0, sweep0 + sweep, 6, CL_DIM);
    double frac = s->speed_kmh / vmax; if (frac < 0) frac = 0; if (frac > 1) frac = 1;
    uint32_t col = s->speed_kmh < 80 ? CL_GREEN : s->speed_kmh < 110 ? CL_AMBER : CL_RED;
    for (int k = 0; k < 4; k++) fb_arc(f, cx, cy, r - 3 - k * 2, sweep0, sweep0 + sweep * frac, 3, col);
    for (int v = 0; v <= 140; v += 10) {
        double a = (sweep0 + sweep * v / vmax) * 3.14159265 / 180.0;
        int major = v % 20 == 0, r0 = r - (major ? 34 : 22);
        fb_line(f, cx + (int)(r0 * cos(a)), cy + (int)(r0 * sin(a)), cx + (int)((r - 12) * cos(a)), cy + (int)((r - 12) * sin(a)), major ? 4 : 2, CL_TEXT);
        if (major) { snprintf(buf, sizeof buf, "%d", v); fb_text_center(f, cx + (int)((r - 62) * cos(a)), cy + (int)((r - 62) * sin(a)) - 7, 2, CL_TEXT, buf); }
    }
    double na = (sweep0 + sweep * frac) * 3.14159265 / 180.0;                   /* needle */
    fb_line(f, cx, cy, cx + (int)((r - 45) * cos(na)), cy + (int)((r - 45) * sin(na)), 6, CL_RED);
    fb_disc(f, cx, cy, 16, CL_TEXT);
    snprintf(buf, sizeof buf, "%d", (int)(s->speed_kmh + 0.5));
    fb_text_center(f, cx, cy + 50, 8, CL_TEXT, buf);
    fb_text_center(f, cx, cy + 115, 3, CL_DIM, "KM/H");

    /* right side: gear, battery, trip, warning lights */
    int px = 640;
    fb_text(f, px, 80, 2, CL_DIM, "GEAR");
    snprintf(buf, sizeof buf, "%c", s->gear);
    fb_text(f, px, 110, 10, s->gear == 'D' ? CL_GREEN : s->gear == 'R' ? CL_AMBER : CL_TEXT, buf);
    fb_text(f, px + 150, 80, 2, CL_DIM, "BATTERY");
    fb_frame(f, px + 150, 110, 200, 44, 3, CL_TEXT); fb_rect(f, px + 354, 122, 8, 20, CL_TEXT);
    int bw = (int)(188 * s->battery_pct / 100.0);
    fb_rect(f, px + 156, 116, bw, 32, s->battery_pct > 30 ? CL_GREEN : s->battery_pct > 15 ? CL_AMBER : CL_RED);
    snprintf(buf, sizeof buf, "%d%%", (int)(s->battery_pct + 0.5)); fb_text(f, px + 150, 168, 4, CL_TEXT, buf);
    fb_text(f, px + 150, 230, 2, CL_DIM, "TRIP");
    snprintf(buf, sizeof buf, "%.1f KM", s->km); fb_text(f, px + 150, 255, 4, CL_TEXT, buf);

    struct { const char *name; int on; uint32_t c; } lights[3] = { { "ABS", s->abs_on, CL_AMBER }, { "BRAKE", s->brake_on, CL_RED }, { "LINK", s->link_ok, CL_GREEN } };
    for (int i = 0; i < 3; i++) {
        int x = px + i * 120, y = 400;
        fb_rect(f, x, y, 100, 64, lights[i].on ? lights[i].c : RGB(30, 34, 46));
        fb_text_center(f, x + 50, y + 22, 2, lights[i].on ? CL_BG : CL_DIM, lights[i].name);
    }
    /* turn signals */
    fb_text(f, 24, 520, 8, s->turn_left ? CL_GREEN : RGB(30, 34, 46), "<");
    fb_text(f, f->w - 24 - text_width(8, ">"), 520, 8, s->turn_right ? CL_GREEN : RGB(30, 34, 46), ">");
}
#endif
