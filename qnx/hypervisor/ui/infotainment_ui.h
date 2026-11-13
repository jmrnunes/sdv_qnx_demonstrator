/* The crude infotainment scene (1280 x 800): six buttons, a volume slider and a readout of the last touch.
 * Pure drawing plus hit tests; the state comes in as a struct. Written for this project (docs/studies/S06). */
#ifndef INFOTAINMENT_UI_H
#define INFOTAINMENT_UI_H
#include <stdio.h>
#include "ui_draw.h"

typedef struct {
    unsigned long frame;
    int uptime_s;
    int touch_x, touch_y, touch_down;      /* the last touch parsed from the ring */
    unsigned long events, dropped;         /* events parsed, events the host dropped (ring full) */
    int selected;                          /* button 0..5 last pressed, -1 none */
    double volume;                         /* 0..1, set by touching the slider */
} info_state_t;

#define IN_BG     RGB(18, 22, 34)
#define IN_PANEL  RGB(34, 42, 62)
#define IN_SEL    RGB(40, 120, 220)
#define IN_TEXT   RGB(235, 240, 250)
#define IN_DIM    RGB(120, 130, 155)
#define IN_ACCENT RGB(255, 190, 60)

#define IN_BTN_W 360
#define IN_BTN_H 150
static const char *const IN_LABELS[6] = { "MEDIA", "NAV", "PHONE", "CLIMATE", "LIGHTS", "SETTINGS" };
static inline int in_btn_x(int i) { return 60 + (i % 3) * 400; }
static inline int in_btn_y(int i) { return 130 + (i / 3) * 190; }
#define IN_SLIDER_X 60
#define IN_SLIDER_Y 560
#define IN_SLIDER_W 1160
#define IN_SLIDER_H 60

static inline int info_hit_button(int x, int y) {
    for (int i = 0; i < 6; i++) if (x >= in_btn_x(i) && x < in_btn_x(i) + IN_BTN_W && y >= in_btn_y(i) && y < in_btn_y(i) + IN_BTN_H) return i;
    return -1;
}
static inline int info_hit_slider(int x, int y) { return x >= IN_SLIDER_X && x < IN_SLIDER_X + IN_SLIDER_W && y >= IN_SLIDER_Y - 20 && y < IN_SLIDER_Y + IN_SLIDER_H + 20; }

static inline void info_draw(fb_t *f, const info_state_t *s) {
    char buf[96];
    fb_clear(f, IN_BG);
    fb_rect(f, 0, 0, f->w, 70, IN_PANEL);
    fb_text(f, 24, 20, 4, IN_TEXT, "INFOTAINMENT");
    snprintf(buf, sizeof buf, "RUNNING IN THE LINUX GUEST   UP %d S   FRAME %lu", s->uptime_s, s->frame);
    fb_text(f, f->w - 24 - text_width(2, buf), 27, 2, IN_DIM, buf);
    for (int i = 0; i < 6; i++) {
        int x = in_btn_x(i), y = in_btn_y(i), sel = i == s->selected;
        fb_rect(f, x, y, IN_BTN_W, IN_BTN_H, sel ? IN_SEL : IN_PANEL);
        fb_frame(f, x, y, IN_BTN_W, IN_BTN_H, 3, sel ? IN_TEXT : IN_DIM);
        fb_text_center(f, x + IN_BTN_W / 2, y + IN_BTN_H / 2 - 14, 4, IN_TEXT, IN_LABELS[i]);
    }
    snprintf(buf, sizeof buf, "VOLUME %d%%", (int)(s->volume * 100 + 0.5));
    fb_text(f, IN_SLIDER_X, IN_SLIDER_Y - 50, 3, IN_TEXT, buf);
    fb_rect(f, IN_SLIDER_X, IN_SLIDER_Y, IN_SLIDER_W, IN_SLIDER_H, IN_PANEL);
    fb_rect(f, IN_SLIDER_X, IN_SLIDER_Y, (int)(IN_SLIDER_W * s->volume), IN_SLIDER_H, IN_ACCENT);
    fb_frame(f, IN_SLIDER_X, IN_SLIDER_Y, IN_SLIDER_W, IN_SLIDER_H, 3, IN_DIM);
    fb_rect(f, 0, 700, f->w, 100, IN_PANEL);
    snprintf(buf, sizeof buf, "TOUCH %s  X=%d Y=%d   EVENTS PARSED %lu   DROPPED %lu", s->touch_down ? "DOWN" : "UP  ", s->touch_x, s->touch_y, s->events, s->dropped);
    fb_text(f, 24, 724, 3, IN_TEXT, buf);
    fb_text(f, 24, 764, 2, IN_DIM, "THESE NUMBERS ARE READ BY THE LINUX GUEST FROM THE SHARED TOUCH RING");
    if (s->touch_down) {                                           /* the touch point, drawn by Linux where it parsed it */
        fb_disc(f, s->touch_x, s->touch_y, 26, IN_ACCENT);
        fb_line(f, s->touch_x - 44, s->touch_y, s->touch_x + 44, s->touch_y, 3, IN_TEXT);
        fb_line(f, s->touch_x, s->touch_y - 44, s->touch_x, s->touch_y + 44, 3, IN_TEXT);
    }
}
#endif
