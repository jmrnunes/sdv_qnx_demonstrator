/* The vehicle attitude application of the infotainment (README, later features; docs/architecture/infotainment_design.md): the
 * inclination (pitch and roll), the heading and the acceleration of the vehicle, in two modes switched by a button:
 *   aircraft mode - an artificial horizon with a pitch ladder, a roll scale, a heading tape and a slip ball;
 *   raw mode      - four dials: compass heading, pitch, roll, and the acceleration seen from above.
 * Both warn before a limit is reached: yellow from ATT_WARN degrees, red from ATT_RANGE degrees of pitch or roll (the scale ends there;
 * beyond it the display stays at its limit). In aircraft mode the colour of the ground changes.
 * Included by infotainment_ui.h, after its colours, fonts and helpers; it draws into the main area (x from AREA_X, y below 700).
 * The data is simulated for now (info_tick): no sensor is connected to the Linux guest yet. Written for this project (S10). */
#ifndef ATTITUDE_UI_H
#define ATTITUDE_UI_H

#define ATT_RANGE 45.0                       /* the limit of the scale in degrees; red from here */
#define ATT_WARN  30.0                       /* yellow from here */
#define ATT_PPD   6.0                        /* pixels per degree of pitch in the horizon */
#define ATT_G_RANGE 0.6                      /* acceleration at the edge of the acceleration dial, in g */
#define IN_YELLOW RGB(255, 196, 0)
#define IN_WARNRED RGB(255, 70, 60)

/* aircraft mode: the horizon box and the readouts beside it */
#define ATT_BX 150
#define ATT_BY 90
#define ATT_BW 640
#define ATT_BH 560
#define ATT_PX 830                           /* readouts: x from here */
/* mode switch, top right of the main area */
#define ATT_TOG_X 1000
#define ATT_TOG_Y 20
#define ATT_TOG_W 250
#define ATT_TOG_H 52
/* raw mode: four dials in a row */
#define ATT_DIAL_R 118
#define ATT_DIAL_CY 330
static const int ATT_DIAL_CX[4] = { 287, 562, 837, 1112 };

/* 0 = normal, 1 = close to the limit (yellow), 2 = at or past it (red) */
static inline int att_warn(double deg) { double a = fabs(deg); return a >= ATT_RANGE ? 2 : a >= ATT_WARN ? 1 : 0; }
static inline int att_worst(const att_state_t *a) { int p = att_warn(a->pitch), r = att_warn(a->roll); return p > r ? p : r; }
static inline uint32_t att_colour(int warn) { return warn == 2 ? IN_WARNRED : warn == 1 ? IN_YELLOW : IN_TEXT; }

/* the simulated vehicle: calm at first, then tilting further and further, then calm again (about 2 minutes), so every colour is seen */
static inline void att_simulate(att_state_t *a, double t) {
    double ar = 20 + 28 * (0.5 + 0.5 * sin(0.05 * t)), ap = 10 + 32 * (0.5 + 0.5 * sin(0.043 * t + 1.0));
    a->roll = ar * sin(0.31 * t); a->pitch = ap * sin(0.23 * t + 0.6);
    a->heading = fmod(t * 6.0, 360.0);
    a->a_lat = 0.45 * sin(0.9 * t) * sin(0.2 * t); a->a_long = 0.35 * sin(0.6 * t + 1.0);
}

static inline uint32_t att_mix(uint32_t a, uint32_t b, double t) {            /* t = 0: a, t = 1: b */
    int r = (int)(((a >> 16) & 255) * (1 - t) + ((b >> 16) & 255) * t), g = (int)(((a >> 8) & 255) * (1 - t) + ((b >> 8) & 255) * t), bl = (int)((a & 255) * (1 - t) + (b & 255) * t);
    return RGB(r, g, bl);
}
static inline void att_rot(double cx, double cy, double dx, double dy, double deg, float *x, float *y) {    /* (dx, dy) turned clockwise by deg on the screen */
    double r = deg * M_PI / 180, c = cos(r), s = sin(r); *x = (float)(cx + dx * c - dy * s); *y = (float)(cy + dx * s + dy * c);
}
static inline void att_line_rot(fb_t *f, double cx, double cy, double dx0, double dy0, double dx1, double dy1, double deg, double w, uint32_t c) {
    float x0, y0, x1, y1; att_rot(cx, cy, dx0, dy0, deg, &x0, &y0); att_rot(cx, cy, dx1, dy1, deg, &x1, &y1); fb_aaline(f, x0, y0, x1, y1, (float)w, c, 1);
}
static inline void att_text_deg(char *b, size_t n, const char *fmt, double v) { snprintf(b, n, fmt, v); strncat(b, "\260", n - strlen(b) - 1); }    /* degree sign appended: the C library drops a character after a byte above 127 in a format */

/* ---------------- aircraft mode ---------------- */
static inline void att_draw_horizon(fb_t *f, const att_state_t *a) {
    fb_t b = { f->px + (size_t)ATT_BY * f->stride + ATT_BX, ATT_BW, ATT_BH, f->stride };        /* a window on the box: drawing outside it is cut off */
    int warn = att_worst(a);
    double pc = in_clamp(a->pitch, -ATT_RANGE, ATT_RANGE), rc = in_clamp(a->roll, -ATT_RANGE, ATT_RANGE);
    uint32_t sky = RGB(46, 112, 200), gnd = warn == 2 ? RGB(190, 38, 38) : warn == 1 ? RGB(205, 158, 18) : RGB(122, 84, 45);
    double phi = rc * M_PI / 180, c = cos(phi), sn = sin(phi), P = pc * ATT_PPD, cx = ATT_BW / 2.0, cy = ATT_BH / 2.0;
    /* the horizon: a point is sky where v = dy*cos + dx*sin is less than P (dx, dy from the centre); one row at a time, the edge smoothed over one pixel */
    for (int y = 0; y < ATT_BH; y++) {
        uint32_t *row = b.px + (size_t)y * b.stride; double base = (y + 0.5 - cy) * c - P;
        if (fabs(sn) < 1e-4) { uint32_t col = att_mix(sky, gnd, in_clamp(base + 0.5, 0, 1)); for (int x = 0; x < ATT_BW; x++) row[x] = col; continue; }
        double xt = -base / sn + cx - 0.5, hw = 0.5 / fabs(sn);
        int xa = (int)in_clamp(floor(xt - hw), 0, ATT_BW), xb = (int)in_clamp(ceil(xt + hw), 0, ATT_BW);
        uint32_t left = sn > 0 ? sky : gnd, right = sn > 0 ? gnd : sky;
        for (int x = 0; x < xa; x++) row[x] = left;
        for (int x = xa; x < xb; x++) row[x] = att_mix(sky, gnd, in_clamp(base + (x + 0.5 - cx) * sn + 0.5, 0, 1));
        for (int x = xb; x < ATT_BW; x++) row[x] = right;
    }
    /* the pitch ladder, turned with the horizon; the marks near the limit are yellow and red */
    double vh = P;                                                                    /* the horizon's offset along the vertical axis */
    float x0, y0, x1, y1;
    { double dx0 = -900 * c + vh * sn, dy0 = vh * c + 900 * sn, dx1 = 900 * c + vh * sn, dy1 = vh * c - 900 * sn; fb_aaline(&b, cx + dx0, cy + dy0, cx + dx1, cy + dy1, 3, IN_TEXT, 1); }
    for (int p = -45; p <= 45; p += 5) {
        if (!p) continue;
        double vm = (pc - p) * ATT_PPD, L = p % 10 == 0 ? 70 : 35; uint32_t col = abs(p) >= 45 ? IN_WARNRED : abs(p) >= 30 ? IN_YELLOW : IN_TEXT;
        x0 = (float)(cx - L * c + vm * sn); y0 = (float)(cy + vm * c + L * sn); x1 = (float)(cx + L * c + vm * sn); y1 = (float)(cy + vm * c - L * sn);
        fb_aaline(&b, x0, y0, x1, y1, 3, col, 1);
        if (p % 10 == 0) {
            char t[8]; snprintf(t, sizeof t, "%d", abs(p));
            font_text_center(&b, &INF_NOTE, x0 - 24 * c, y0 - 24 * sn, col, t); font_text_center(&b, &INF_NOTE, x1 + 24 * c, y1 + 24 * sn, col, t);
        }
    }
    /* the roll scale on top, fixed, with a pointer that follows the roll */
    for (int d = -45; d <= 45; d += 5) {
        double len = d % 10 == 0 ? 16 : 9; uint32_t col = abs(d) >= 45 ? IN_WARNRED : abs(d) >= 30 ? IN_YELLOW : IN_TEXT;
        att_line_rot(&b, cx, cy, 0, -250, 0, -250 - len, d, abs(d) >= 30 ? 4 : 3, col);
    }
    { float tx, ty, lx, ly, rx, ry; att_rot(cx, cy, 0, -246, rc, &tx, &ty); att_rot(cx, cy, -11, -224, rc, &lx, &ly); att_rot(cx, cy, 11, -224, rc, &rx, &ry);
      fb_aatri(&b, tx, ty, lx, ly, rx, ry, IN_ACCENT, 1); }
    /* the vehicle symbol, fixed in the middle */
    fb_aaline(&b, cx - 115, cy, cx - 42, cy, 6, IN_ACCENT, 1); fb_aaline(&b, cx - 42, cy, cx - 42, cy + 14, 6, IN_ACCENT, 1);
    fb_aaline(&b, cx + 115, cy, cx + 42, cy, 6, IN_ACCENT, 1); fb_aaline(&b, cx + 42, cy, cx + 42, cy + 14, 6, IN_ACCENT, 1);
    fb_aadisc(&b, (float)cx, (float)cy, 6, IN_ACCENT, 1);
    /* the slip ball: sideways acceleration */
    int ty2 = ATT_BH - 44 - 34;
    fb_aaline(&b, (float)cx - 92, (float)ty2, (float)cx + 92, (float)ty2, 24, RGB(10, 13, 22), 1);
    fb_aaline(&b, (float)cx - 16, (float)ty2 - 12, (float)cx - 16, (float)ty2 + 12, 2, IN_DIM, 1); fb_aaline(&b, (float)cx + 16, (float)ty2 - 12, (float)cx + 16, (float)ty2 + 12, 2, IN_DIM, 1);
    fb_aadisc(&b, (float)(cx + in_clamp(a->a_lat / 0.5, -1, 1) * 76), (float)ty2, 10, IN_TEXT, 1);
    /* the heading tape along the bottom: 8 pixels per degree, ticks every 5 */
    fb_rect(&b, 0, ATT_BH - 44, ATT_BW, 44, RGB(10, 13, 22));
    for (int d = (int)floor(a->heading - 42); d <= (int)ceil(a->heading + 42); d++) {
        if (d % 5) continue;
        int x = (int)(cx + (d - a->heading) * 8), dd = ((d % 360) + 360) % 360, major = dd % 10 == 0;
        fb_rect(&b, x - 1, ATT_BH - 44, 2, major ? 14 : 8, IN_TEXT);
        if (major) {
            char t[8]; const char *card = dd == 0 ? "N" : dd == 90 ? "E" : dd == 180 ? "S" : dd == 270 ? "W" : NULL;
            if (card) snprintf(t, sizeof t, "%s", card); else snprintf(t, sizeof t, "%02d", dd / 10);
            font_text_center(&b, &INF_SUB, x, ATT_BH - 14, card ? IN_ACCENT : IN_TEXT, t);
        }
    }
    fb_aatri(&b, (float)cx, ATT_BH - 44, (float)cx - 9, ATT_BH - 44 + 14, (float)cx + 9, ATT_BH - 44 + 14, IN_ACCENT, 1);
    fb_frame(f, ATT_BX - 2, ATT_BY - 2, ATT_BW + 4, ATT_BH + 4, 2, att_colour(warn) == IN_TEXT ? IN_DIM : att_colour(warn));
}

static inline void att_readout(fb_t *f, int y, const char *label, const char *value, uint32_t c) {
    font_text(f, &INF_SUB, ATT_PX, y, IN_DIM, label); font_text(f, &INF_NUM, ATT_PX, y + 52, c, value);
}
static inline void att_draw_readouts(fb_t *f, const att_state_t *a) {
    char b[40];
    att_text_deg(b, sizeof b, "%+.1f", a->pitch); att_readout(f, 110, "Pitch", b, att_colour(att_warn(a->pitch)));
    att_text_deg(b, sizeof b, "%+.1f", a->roll);  att_readout(f, 220, "Roll", b, att_colour(att_warn(a->roll)));
    att_text_deg(b, sizeof b, "%.0f", a->heading); att_readout(f, 330, "Heading", b, IN_TEXT);
    snprintf(b, sizeof b, "%+.2f g", a->a_lat);  font_text(f, &INF_SUB, ATT_PX, 450, IN_DIM, "Sideways");     font_text(f, &INF_ITEM, ATT_PX + 150, 450, IN_TEXT, b);
    snprintf(b, sizeof b, "%+.2f g", a->a_long); font_text(f, &INF_SUB, ATT_PX, 490, IN_DIM, "Forward");      font_text(f, &INF_ITEM, ATT_PX + 150, 490, IN_TEXT, b);
    int w = att_worst(a);
    if (w) font_text(f, &INF_ITEM, ATT_PX, 560, att_colour(w), w == 2 ? "TILT LIMIT" : "TILT");
    font_text(f, &INF_NOTE, ATT_PX, 640, IN_DIM, "simulated data: no sensor is connected yet");
}

/* ---------------- raw mode ---------------- */
static uint32_t *att_raw_bg;                       /* the static part of the four dials, drawn once into a buffer the size of the frame */

static inline void att_dial_arc(fb_t *g, int cx, int cy) {                  /* the scale of the pitch and roll dials: 270 degrees, zero at the top */
    fb_aaring(g, cx, cy, 98, 106, 180, 360, RGB(60, 78, 118), 1);                         /* -30 to +30 */
    fb_aaring(g, cx, cy, 98, 106, 135, 180, IN_YELLOW, 1); fb_aaring(g, cx, cy, 98, 106, 360, 405, IN_YELLOW, 1);
    for (int v = -45; v <= 45; v += 15) {
        double ang = 135 + 3.0 * (v + 45); uint32_t col = abs(v) >= 45 ? IN_WARNRED : abs(v) >= 30 ? IN_YELLOW : IN_TEXT;
        double ca = cos(ang * M_PI / 180), sa = sin(ang * M_PI / 180);
        fb_aaline(g, (float)(cx + 92 * ca), (float)(cy + 92 * sa), (float)(cx + 112 * ca), (float)(cy + 112 * sa), 3, col, 1);
        char t[8]; snprintf(t, sizeof t, "%d", abs(v)); font_text_center(g, &INF_NOTE, cx + 76 * ca, cy + 76 * sa, col, t);
    }
}
static inline void att_raw_static(fb_t *g) {
    fb_clear(g, IN_BG);
    static const char *const titles[4] = { "Heading", "Pitch", "Roll", "Acceleration, from above" };
    for (int i = 0; i < 4; i++) {
        int cx = ATT_DIAL_CX[i], cy = ATT_DIAL_CY;
        fb_aadisc(g, cx, cy, ATT_DIAL_R, IN_PANEL2, 1); fb_aaring(g, cx, cy, ATT_DIAL_R - 2, ATT_DIAL_R + 1, 0, 360, IN_PANEL, 1);
        font_text_center(g, &INF_SUB, cx, cy + ATT_DIAL_R + 78, IN_DIM, titles[i]);
    }
    int cx = ATT_DIAL_CX[0], cy = ATT_DIAL_CY;                                        /* compass: ticks every 10 degrees, the letters */
    for (int d = 0; d < 360; d += 10) {
        double ca = sin(d * M_PI / 180), sa = -cos(d * M_PI / 180); int major = d % 30 == 0;
        fb_aaline(g, (float)(cx + (major ? 94 : 100) * ca), (float)(cy + (major ? 94 : 100) * sa), (float)(cx + 110 * ca), (float)(cy + 110 * sa), major ? 3 : 2, IN_TEXT, 1);
    }
    font_text_center(g, &INF_LABEL, cx, cy - 74, IN_ACCENT, "N"); font_text_center(g, &INF_LABEL, cx + 74, cy, IN_TEXT, "E");
    font_text_center(g, &INF_LABEL, cx, cy + 74, IN_TEXT, "S");   font_text_center(g, &INF_LABEL, cx - 74, cy, IN_TEXT, "W");
    att_dial_arc(g, ATT_DIAL_CX[1], ATT_DIAL_CY); att_dial_arc(g, ATT_DIAL_CX[2], ATT_DIAL_CY);
    cx = ATT_DIAL_CX[3];                                                              /* acceleration from above: rings at 0.2, 0.4 and 0.6 g, a cross */
    for (int k = 1; k <= 3; k++) fb_aaring(g, cx, cy, k * 100 / 3.0f - 1, k * 100 / 3.0f + 1, 0, 360, k == 3 ? IN_DIM : IN_PANEL, 1);
    fb_aaline(g, cx - 108, cy, cx + 108, cy, 2, IN_PANEL, 1); fb_aaline(g, cx, cy - 108, cx, cy + 108, 2, IN_PANEL, 1);
    font_text_center(g, &INF_NOTE, cx, cy - 84, IN_DIM, "forward");
}
static inline void att_raw_prepare(void) {
    if (att_raw_bg) return;
    att_raw_bg = malloc((size_t)IN_W * IN_H * 4); fb_t g = { att_raw_bg, IN_W, IN_H, IN_W }; att_raw_static(&g);
}
static inline void att_car(fb_t *f, double cx, double cy, double deg, int side, uint32_t c) {      /* a small vehicle outline, side view or rear view, turned by deg */
    static const double side_body[4][2] = { { -46, -4 }, { 46, -4 }, { 46, 12 }, { -46, 12 } }, side_cab[4][2] = { { -22, -4 }, { -12, -20 }, { 24, -20 }, { 32, -4 } };
    static const double rear_body[4][2] = { { -34, -10 }, { 34, -10 }, { 34, 12 }, { -34, 12 } }, rear_cab[4][2] = { { -24, -10 }, { -17, -26 }, { 17, -26 }, { 24, -10 } };
    const double (*body)[2] = side ? side_body : rear_body, (*cab)[2] = side ? side_cab : rear_cab;
    for (int i = 0; i < 4; i++) {
        int j = (i + 1) % 4; att_line_rot(f, cx, cy, body[i][0], body[i][1], body[j][0], body[j][1], deg, 3, c);
        if (i < 3) att_line_rot(f, cx, cy, cab[i][0], cab[i][1], cab[i + 1][0], cab[i + 1][1], deg, 3, c);
    }
    float wx, wy; double wxs[2] = { side ? -28 : -34, side ? 28 : 34 };
    for (int k = 0; k < 2; k++) { att_rot(cx, cy, wxs[k], 14, deg, &wx, &wy); fb_aadisc(f, wx, wy, 9, c, 1); }
}
static inline void att_needle(fb_t *f, int cx, int cy, double value, uint32_t c) {         /* on the 270 degree scale of the pitch and roll dials */
    double ang = (135 + 3.0 * (in_clamp(value, -ATT_RANGE, ATT_RANGE) + 45)) * M_PI / 180;
    fb_aaline(f, cx, cy, (float)(cx + 100 * cos(ang)), (float)(cy + 100 * sin(ang)), 5, c, 1); fb_aadisc(f, cx, cy, 8, c, 1);
}
static inline void att_draw_raw(fb_t *f, const att_state_t *a) {
    att_raw_prepare();
    for (int y = 120; y < 600; y++) memcpy(f->px + (size_t)y * f->stride + 150, att_raw_bg + (size_t)y * IN_W + 150, 1100 * 4);        /* the static dials */
    char b[40]; int cy = ATT_DIAL_CY, vy = cy + ATT_DIAL_R + 44;
    double hd = a->heading * M_PI / 180; int cx = ATT_DIAL_CX[0];                                   /* heading */
    fb_aaline(f, cx, cy, (float)(cx + 96 * sin(hd)), (float)(cy - 96 * cos(hd)), 5, IN_ACCENT, 1); fb_aadisc(f, cx, cy, 8, IN_ACCENT, 1);
    att_text_deg(b, sizeof b, "%.0f", a->heading); font_text_center(f, &INF_NUM, cx, vy, IN_TEXT, b);
    uint32_t pc = att_colour(att_warn(a->pitch)), rc = att_colour(att_warn(a->roll));              /* pitch and roll */
    att_car(f, ATT_DIAL_CX[1], cy + 6, -in_clamp(a->pitch, -ATT_RANGE, ATT_RANGE), 1, pc); att_needle(f, ATT_DIAL_CX[1], cy, a->pitch, pc);
    att_text_deg(b, sizeof b, "%+.1f", a->pitch); font_text_center(f, &INF_NUM, ATT_DIAL_CX[1], vy, pc, b);
    att_car(f, ATT_DIAL_CX[2], cy + 6, in_clamp(a->roll, -ATT_RANGE, ATT_RANGE), 0, rc); att_needle(f, ATT_DIAL_CX[2], cy, a->roll, rc);
    att_text_deg(b, sizeof b, "%+.1f", a->roll); font_text_center(f, &INF_NUM, ATT_DIAL_CX[2], vy, rc, b);
    cx = ATT_DIAL_CX[3];                                                                              /* acceleration: the dot moves the way the vehicle accelerates */
    double dx = a->a_lat / ATT_G_RANGE * 100, dy = -a->a_long / ATT_G_RANGE * 100, r = hypot(dx, dy); if (r > 100) { dx *= 100 / r; dy *= 100 / r; }
    fb_aaline(f, cx, cy, (float)(cx + dx), (float)(cy + dy), 3, IN_DIM, 1); fb_aadisc(f, (float)(cx + dx), (float)(cy + dy), 11, IN_ACCENT, 1);
    snprintf(b, sizeof b, "%.2f g", hypot(a->a_lat, a->a_long)); font_text_center(f, &INF_NUM, cx, vy, IN_TEXT, b);
    int w = att_worst(a);
    if (w) font_text(f, &INF_ITEM, 1000, 620, att_colour(w), w == 2 ? "TILT LIMIT" : "TILT");
    font_text(f, &INF_NOTE, 150, 660, IN_DIM, "simulated data: no sensor is connected yet");
}

/* ---------------- the application ---------------- */
static inline void att_draw(fb_t *f, const att_state_t *a) {
    font_text(f, &INF_TITLE, AREA_X + 30, 56, IN_TEXT, "Attitude");
    fb_rect(f, ATT_TOG_X, ATT_TOG_Y, ATT_TOG_W, ATT_TOG_H, IN_PANEL2); fb_frame(f, ATT_TOG_X, ATT_TOG_Y, ATT_TOG_W, ATT_TOG_H, 2, IN_PANEL);
    fb_rect(f, ATT_TOG_X + (a->mode ? ATT_TOG_W / 2 : 0), ATT_TOG_Y, ATT_TOG_W / 2, ATT_TOG_H, IN_SEL);
    font_text_center(f, &INF_LABEL, ATT_TOG_X + ATT_TOG_W / 4, ATT_TOG_Y + ATT_TOG_H / 2, IN_TEXT, "Aircraft");
    font_text_center(f, &INF_LABEL, ATT_TOG_X + 3 * ATT_TOG_W / 4, ATT_TOG_Y + ATT_TOG_H / 2, IN_TEXT, "Raw");
    if (a->mode) att_draw_raw(f, a); else { att_draw_horizon(f, a); att_draw_readouts(f, a); }
}
#endif
