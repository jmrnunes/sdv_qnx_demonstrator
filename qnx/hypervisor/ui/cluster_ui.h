/* The instrument cluster scene (1024 x 600): a speed gauge on the left, a motor rpm gauge on the right, an information area and
 * the gear in the middle, a battery bar and a motor temperature bar, and a row of warning lights. The layout follows a reference
 * picture the project author supplied (two round gauges, a centre column, a row of icons); every shape, icon and colour here is
 * drawn for this project, no artwork or brand mark is used. Written for this project (docs/studies/S06, S08).
 *
 * cluster_bg() draws everything that does not change, once, into a background buffer (slow, smooth edges). cluster_dyn() draws
 * the parts that change on top of a copy of that background, every frame (needles, numbers, bars, lights, message). */
#ifndef CLUSTER_UI_H
#define CLUSTER_UI_H
#include <stdio.h>
#include <string.h>
#include "ui_draw.h"
#include "ui_font.h"
#include "font_data.h"          /* roboto_regular[] and roboto_medium[], made by build_ui.sh from third_party/ */

typedef struct {
    double speed_kmh;      /* 0 to 240 */
    double rpm;            /* motor speed in revolutions per minute, 0 to 8000 */
    double battery_pct;    /* 0 to 100 */
    double range_km;
    double soc_temp_c;     /* temperature of the computer's processor chip in degrees C; negative = no reading */
    char gear;             /* 'P' 'R' 'N' 'D' */
    int abs_on, obstacle_on, fault_on, brake_on, battery_warn, link_ok;
    int low_beam_on, high_beam_on; /* the medium (dipped) beam, a green icon left of the gear selector; the high beam, a dark blue icon beside it */
    int turn_left, turn_right;     /* already blinking: 1 = lit now */
    const char *message;           /* up to about 14 characters, shown in the panel */
    unsigned long frame;
    double trip_km;
} cluster_state_t;

#define CL_BLACK  RGB(0, 0, 0)
#define CL_WHITE  RGB(236, 241, 247)
#define CL_DIM    RGB(54, 62, 78)
#define CL_FAINT  RGB(26, 32, 44)
#define CL_BLUE   RGB(40, 130, 230)
#define CL_RED    RGB(232, 34, 44)
#define CL_AMBER  RGB(255, 196, 0)          /* the warning yellow */
#define CL_LABEL  RGB(150, 162, 184)       /* captions: readable on the panel */
#define CL_GREEN  RGB(120, 235, 40)
#define CL_ORANGE RGB(255, 132, 40)
#define CL_NEEDLE_BLUE RGB(110, 185, 255)   /* the speed needle: a light blue (the author's choice) */

/* fonts: Roboto, baked once by cluster_fonts_init() (call it before cluster_bg) */
static font_t CLF_TICK, CLF_BIG, CLF_UNIT, CLF_UNIT2, CLF_END, CLF_CAP, CLF_INFO, CLF_SUB, CLF_MSG, CLF_GEAR, CLF_ICON, CLF_FOOT;
static inline void cluster_fonts_init(void) {
    font_bake(&CLF_TICK, roboto_regular, 24);  font_bake(&CLF_BIG, roboto_medium, 50);   font_bake(&CLF_UNIT, roboto_regular, 22);
    font_bake(&CLF_UNIT2, roboto_regular, 18); font_bake(&CLF_END, roboto_medium, 20);   font_bake(&CLF_CAP, roboto_regular, 19);
    font_bake(&CLF_INFO, roboto_medium, 30);   font_bake(&CLF_SUB, roboto_regular, 18);  font_bake(&CLF_MSG, roboto_medium, 34);
    font_bake(&CLF_GEAR, roboto_medium, 40);   font_bake(&CLF_ICON, roboto_medium, 18);  font_bake(&CLF_FOOT, roboto_regular, 12);
}

/* geometry */
#define CL_LCX 196
#define CL_RCX 828
#define CL_CY  250
#define CL_R   168
#define CL_SWEEP0 135.0
#define CL_SWEEP  270.0

static inline void cl_pol(int cx, int cy, double r, double deg, float *x, float *y) { *x = cx + (float)(r * cos(deg * M_PI / 180.0)); *y = cy + (float)(r * sin(deg * M_PI / 180.0)); }

/* One round gauge: scale ring, blue haze on the face, ticks and numbers every `step`, inner ring, optional red zone. */
static void cl_gauge_bg(fb_t *f, int cx, int cy, int vmax, int step, int redfrom, int labeldiv) {
    char buf[16];
    for (int i = 0; i < 12; i++) fb_aaring(f, cx, cy, CL_R - 70 - i * 3, CL_R - 56 - i * 3 + 14, CL_SWEEP0 + 20, CL_SWEEP0 + CL_SWEEP - 20, CL_BLUE, 0.035f);   /* face haze */
    fb_aaring(f, cx, cy, CL_R + 6, CL_R + 9, CL_SWEEP0 - 3, CL_SWEEP0 + CL_SWEEP + 3, CL_WHITE, 0.9f);                                                  /* outer arc */
    fb_aaring(f, cx, cy, CL_R - 14, CL_R - 12, CL_SWEEP0 - 3, CL_SWEEP0 + CL_SWEEP + 3, CL_BLUE, 0.45f);                                                /* inner thin arc */
    fb_aaring(f, cx, cy, 90, 92, 0, 360, CL_DIM, 1.0f);                                                                                                  /* ring round the readout */
    if (redfrom > 0) {
        double a0 = CL_SWEEP0 + CL_SWEEP * redfrom / vmax;
        for (int i = 0; i < 4; i++) fb_aaring(f, cx, cy, CL_R - 40 + i * 6, CL_R - 14, a0, CL_SWEEP0 + CL_SWEEP + 3, CL_RED, 0.05f + 0.04f * i);   /* red zone haze */
        fb_aaring(f, cx, cy, CL_R - 14, CL_R + 5, a0, CL_SWEEP0 + CL_SWEEP + 3, CL_RED, 0.95f);
    }
    for (int v = 0; v <= vmax; v += step / 2) {
        double a = CL_SWEEP0 + CL_SWEEP * v / vmax; int major = (v % step) == 0; float x0, y0, x1, y1;
        cl_pol(cx, cy, CL_R - (major ? 34 : 24), a, &x0, &y0); cl_pol(cx, cy, CL_R - 12, a, &x1, &y1);
        fb_aaline(f, x0, y0, x1, y1, major ? 4.0f : 2.2f, redfrom > 0 && v >= redfrom ? CL_RED : CL_WHITE, 1.0f);
        if (major) { float lx, ly; cl_pol(cx, cy, CL_R - 56, a, &lx, &ly); snprintf(buf, sizeof buf, "%d", v / labeldiv); font_text_center(f, &CLF_TICK, lx, ly, CL_WHITE, buf); }
    }
}

/* a bar with end letters and an icon placeholder, drawn once; the fill is dynamic */
#define CL_BAR_W 190
#define CL_BAR_H 14
static void cl_bar_bg(fb_t *f, int cx, int y, const char *left, const char *right) {
    fb_frame(f, cx - CL_BAR_W / 2 - 2, y - 2, CL_BAR_W + 4, CL_BAR_H + 4, 2, CL_DIM);
    for (int i = 1; i < 4; i++) fb_rect(f, cx - CL_BAR_W / 2 + i * CL_BAR_W / 4, y - 2, 1, CL_BAR_H + 4, CL_DIM);
    font_text_center(f, &CLF_END, cx - CL_BAR_W / 2 - 14, y + CL_BAR_H / 2.0f, CL_WHITE, left);
    font_text_center(f, &CLF_END, cx + CL_BAR_W / 2 + 22, y + CL_BAR_H / 2.0f, CL_WHITE, right);
}
static void cl_bar_fill(fb_t *f, int cx, int y, double pct, uint32_t c) {
    int w = (int)(CL_BAR_W * (pct < 0 ? 0 : pct > 100 ? 100 : pct) / 100.0);
    fb_rect(f, cx - CL_BAR_W / 2, y, w, CL_BAR_H, c);
    fb_rect(f, cx - CL_BAR_W / 2, y, w, 3, RGB(255, 255, 255));            /* highlight line */
}

/* warning icons: each drawn in colour c (dim when off, lit when on) */
static void cl_icon_abs(fb_t *f, int cx, int cy, uint32_t c) { fb_aaring(f, cx, cy, 20, 23, 0, 360, c, 1); fb_aaring(f, cx, cy, 27, 29, 40, 140, c, 1); fb_aaring(f, cx, cy, 27, 29, 220, 320, c, 1); font_text_center(f, &CLF_ICON, cx, cy, c, "ABS"); }
static void cl_icon_obstacle(fb_t *f, int cx, int cy, uint32_t c) { fb_aatri(f, cx, cy - 22, cx - 24, cy + 18, cx + 24, cy + 18, c, 1); fb_aatri(f, cx, cy - 12, cx - 15, cy + 13, cx + 15, cy + 13, CL_BLACK, 1); fb_rect(f, cx - 2, cy - 4, 4, 11, c); fb_rect(f, cx - 2, cy + 9, 4, 3, c); }
static void cl_icon_fault(fb_t *f, int cx, int cy, uint32_t c) { fb_frame(f, cx - 26, cy - 15, 52, 30, 3, c); font_text_center(f, &CLF_ICON, cx, cy, c, "SYS"); }
static void cl_icon_brake(fb_t *f, int cx, int cy, uint32_t c) { font_text_center(f, &CLF_ICON, cx, cy, c, "BRAKE"); }
static void cl_icon_battery(fb_t *f, int cx, int cy, uint32_t c) { fb_frame(f, cx - 22, cy - 13, 44, 26, 3, c); fb_rect(f, cx - 14, cy - 18, 8, 5, c); fb_rect(f, cx + 8, cy - 18, 8, 5, c); fb_rect(f, cx - 13, cy - 1, 10, 3, c); fb_rect(f, cx + 5, cy - 1, 10, 3, c); fb_rect(f, cx + 9, cy - 5, 3, 11, c); }
static void cl_icon_link(fb_t *f, int cx, int cy, uint32_t c) { fb_frame(f, cx - 26, cy - 9, 28, 18, 3, c); fb_frame(f, cx - 2, cy - 9, 28, 18, 3, c); fb_rect(f, cx - 8, cy - 1, 16, 3, c); }

/* low beam: a lamp (half disc) with three beams sloping down to the left; drawn in colour c */
static void cl_icon_lowbeam(fb_t *f, int cx, int cy, uint32_t c) {
    fb_aaring(f, cx + 4, cy, 0, 12, 270, 450, c, 1);
    for (int i = -1; i <= 1; i++) fb_aaline(f, cx - 6, cy + i * 9, cx - 20, cy + i * 9 + 6, 2.6f, c, 1);
}
/* high beam: the same lamp with four straight beams */
static void cl_icon_highbeam(fb_t *f, int cx, int cy, uint32_t c) {
    fb_aaring(f, cx + 4, cy, 0, 12, 270, 450, c, 1);
    for (int i = -2; i <= 1; i++) fb_aaline(f, cx - 6, cy + i * 7 + 3, cx - 20, cy + i * 7 + 3, 2.6f, c, 1);
}
/* side by side, centred on the point where the line through the middle of the gear selector (y = 446) meets the vertical line through
 * the middle of the left turn arrow (x = 320); the low beam on the left, the high beam (dark blue) on the right */
#define CL_BEAM_Y 446
#define CL_LOWBEAM_X 296
#define CL_HIGHBEAM_X 344
#define CL_HIGHBEAM_COLOR RGB(40, 105, 245)

static void cl_icons(fb_t *f, const cluster_state_t *s, int lit_only) {
    if (!lit_only) { cl_icon_lowbeam(f, CL_LOWBEAM_X, CL_BEAM_Y, CL_FAINT); cl_icon_highbeam(f, CL_HIGHBEAM_X, CL_BEAM_Y, CL_FAINT); }
    else {
        if (s->low_beam_on) cl_icon_lowbeam(f, CL_LOWBEAM_X, CL_BEAM_Y, CL_GREEN);
        if (s->high_beam_on) cl_icon_highbeam(f, CL_HIGHBEAM_X, CL_BEAM_Y, CL_HIGHBEAM_COLOR);
    }
    struct { int x; void (*fn)(fb_t *, int, int, uint32_t); int on; uint32_t c; } ic[6] = {
        { 158, cl_icon_abs, s ? s->abs_on : 0, CL_AMBER }, { 262, cl_icon_obstacle, s ? s->obstacle_on : 0, CL_AMBER }, { 356, cl_icon_fault, s ? s->fault_on : 0, CL_AMBER },
        { 652, cl_icon_brake, s ? s->brake_on : 0, CL_RED }, { 740, cl_icon_battery, s ? s->battery_warn : 0, CL_RED }, { 830, cl_icon_link, s ? s->link_ok : 0, CL_GREEN } };
    for (int i = 0; i < 6; i++) { if (lit_only && !ic[i].on) continue; ic[i].fn(f, ic[i].x, 540, lit_only ? ic[i].c : CL_FAINT); }
}

/* ---- static background ---- */
static inline void cluster_bg(fb_t *f) {
    fb_clear(f, CL_BLACK);
    cl_gauge_bg(f, CL_LCX, CL_CY, 240, 20, 0, 1);
    cl_gauge_bg(f, CL_RCX, CL_CY, 80, 10, 65, 10);                        /* rpm in hundreds: labels 0 to 8, red zone from 6.5 */
    font_text_center(f, &CLF_UNIT, CL_LCX, CL_CY + 38, CL_WHITE, "km/h");
    font_text_center(f, &CLF_UNIT2, CL_RCX, CL_CY + 35, CL_WHITE, "RPMx1000");
    /* centre: information area (text only, no panel), road with a vehicle seen from behind, gear selector */
    /* The area at x 372 to 652, y 94 to 254 (the grey rectangle of the reference, a marker for where text goes) is plain black. */
    for (int i = 0; i < 6; i++) fb_aaring(f, 512, 480, 120 - i * 14, 190, 240, 300, CL_BLUE, 0.035f);                 /* glow over the road */
    float vx = 512, vy = 292;                                                                                             /* road edges converge */
    fb_aaline(f, vx - 8, vy, 392, 440, 3.0f, CL_BLUE, 0.7f); fb_aaline(f, vx + 8, vy, 632, 440, 3.0f, CL_BLUE, 0.7f);
    fb_aaline(f, vx - 3, vy + 6, 468, 440, 2.0f, CL_DIM, 0.8f); fb_aaline(f, vx + 3, vy + 6, 556, 440, 2.0f, CL_DIM, 0.8f);
    fb_rect(f, 482, 316, 60, 30, RGB(34, 40, 52)); fb_rect(f, 490, 304, 44, 16, RGB(28, 34, 46));                       /* the vehicle: body, cabin, lamps */
    fb_rect(f, 484, 322, 12, 6, CL_RED); fb_rect(f, 528, 322, 12, 6, CL_RED); fb_rect(f, 486, 346, 10, 6, RGB(10, 12, 16)); fb_rect(f, 528, 346, 10, 6, RGB(10, 12, 16));
    { const char *g[4] = { "P", "R", "N", "D" }; for (int i = 0; i < 4; i++) font_text_center(f, &CLF_GEAR, 512 + (i - 1.5f) * 34, 446, CL_DIM, g[i]); }
    /* bars */
    cl_bar_bg(f, CL_LCX, 372, "E", "F"); cl_bar_bg(f, CL_RCX, 372, "C", "H");
    font_text_center(f, &CLF_CAP, CL_LCX, 353, CL_LABEL, "BATTERY");
    cl_icons(f, NULL, 0);
}

static void cl_needle(fb_t *f, int cx, int cy, double deg, uint32_t c) {
    float x0, y0, x1, y1;
    cl_pol(cx, cy, CL_R * 0.55, deg, &x0, &y0); cl_pol(cx, cy, CL_R * 0.90, deg, &x1, &y1);
    fb_aaline(f, x0, y0, x1, y1, 11.0f, c, 0.16f);          /* glow */
    fb_aaline(f, x0, y0, x1, y1, 6.0f, c, 0.30f);
    fb_aaline(f, x0, y0, x1, y1, 3.0f, c, 1.0f);            /* core */
}

/* ---- dynamic part, drawn on a copy of the background ---- */
static inline void cluster_dyn(fb_t *f, const cluster_state_t *s) {
    char buf[64];
    /* needles */
    double fs = s->speed_kmh / 240.0, fp = s->rpm / 8000.0; if (fs > 1) fs = 1; if (fs < 0) fs = 0; if (fp > 1) fp = 1; if (fp < 0) fp = 0;
    /* The needle is a short segment lying over the band of numbers and ticks (about 0.55 to 0.9 of the radius), as in the reference:
     * it does not run from the centre and does not touch the readout. A soft glow under a thin bright core. */
    cl_needle(f, CL_LCX, CL_CY, CL_SWEEP0 + CL_SWEEP * fs, CL_NEEDLE_BLUE);
    cl_needle(f, CL_RCX, CL_CY, CL_SWEEP0 + CL_SWEEP * fp, CL_WHITE);
    /* numbers */
    snprintf(buf, sizeof buf, "%d", (int)(s->speed_kmh + 0.5)); font_text_center(f, &CLF_BIG, CL_LCX, CL_CY, CL_WHITE, buf);
    snprintf(buf, sizeof buf, "%.1f", s->rpm / 1000.0); font_text_center(f, &CLF_BIG, CL_RCX, CL_CY, CL_WHITE, buf);
    /* gear */
    { const char g[4] = { 'P', 'R', 'N', 'D' }; for (int i = 0; i < 4; i++) if (g[i] == s->gear) { char one[2] = { g[i], 0 }; font_text_center(f, &CLF_GEAR, 512 + (i - 1.5f) * 34, 446, CL_ORANGE, one); } }
    /* bars and the lines under them */
    cl_bar_fill(f, CL_LCX, 372, s->battery_pct, s->battery_pct > 25 ? CL_BLUE : CL_AMBER);
    /* the right bar: the processor's temperature, 30 C empty to 85 C full (85 C is where the firmware throttles) */
    if (s->soc_temp_c >= 0) { cl_bar_fill(f, CL_RCX, 372, (s->soc_temp_c - 30.0) / 55.0 * 100.0, s->soc_temp_c < 70 ? CL_BLUE : s->soc_temp_c < 80 ? CL_AMBER : CL_RED); snprintf(buf, sizeof buf, "CPU TEMP %d", (int)(s->soc_temp_c + 0.5));
        strcat(buf, "\260C"); }          /* not in the format string: QNX's snprintf swallowed the character after a byte above 0x7f there */
    else snprintf(buf, sizeof buf, "CPU TEMP --");
    font_text_center(f, &CLF_CAP, CL_RCX, 353, CL_LABEL, buf);
    snprintf(buf, sizeof buf, "%d km", (int)(s->range_km + 0.5)); font_text_center(f, &CLF_INFO, CL_LCX, 425, CL_WHITE, buf); font_text_center(f, &CLF_SUB, CL_LCX, 449, CL_LABEL, "RANGE");
    snprintf(buf, sizeof buf, "%.1f km", s->trip_km); font_text_center(f, &CLF_INFO, CL_RCX, 425, CL_WHITE, buf); font_text_center(f, &CLF_SUB, CL_RCX, 449, CL_LABEL, "TRIP");
    /* information area: the message */
    font_text_center(f, &CLF_MSG, 512, 170, s->obstacle_on || s->brake_on ? CL_AMBER : CL_WHITE, s->message ? s->message : "");
    /* turn signals and warning lights */
    if (s->turn_left) fb_aatri(f, 304, 40, 336, 24, 336, 56, CL_GREEN, 1); else fb_aatri(f, 304, 40, 336, 24, 336, 56, CL_FAINT, 1);
    if (s->turn_right) fb_aatri(f, 720, 40, 688, 24, 688, 56, CL_GREEN, 1); else fb_aatri(f, 720, 40, 688, 24, 688, 56, CL_FAINT, 1);
    cl_icons(f, s, 1);
    snprintf(buf, sizeof buf, "RANDOM DATA   FRAME %lu", s->frame); font_text_center(f, &CLF_FOOT, 512, 587, CL_FAINT, buf);
}
#endif
