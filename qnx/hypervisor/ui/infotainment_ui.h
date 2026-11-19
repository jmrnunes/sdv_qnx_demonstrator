/* The infotainment scene (1280 x 800), first version of the design in docs/architecture/infotainment_design.md:
 *   - a column on the left, the full height of the screen, that never changes place or look: volume knob, home, back,
 *     open applications and the hazard button at the bottom;
 *   - a bar of application icons along the bottom, to the right of the column;
 *   - the main area with the open application: music (track list and an animation), or a placeholder for the others.
 * Pure drawing plus touch handling on a state struct: no operating-system calls, so the same code runs in the Linux guest and in the
 * laptop self test. info_bg() draws what never changes (once, slow, smooth edges); info_dyn() draws the rest on a copy of it every
 * frame; info_touch() takes one touch event and updates the state. The pictograms are drawn for this project (placeholders until the
 * author supplies chosen icons); the hazard button only shows its state, it sends nothing anywhere. Written for this project (S09). */
#ifndef INFOTAINMENT_UI_H
#define INFOTAINMENT_UI_H
#include <stdio.h>
#include "ui_draw.h"
#include "ui_font.h"
#include "font_data.h"          /* roboto_regular[] and roboto_medium[], made by build_ui.sh from third_party/ */

/* ---- state ---- */
enum { APP_MUSIC, APP_ATTITUDE, APP_NAV, APP_CLIMATE, APP_PHONE, APP_SETTINGS, APP_COUNT };
enum { INF_DOWN = 1, INF_MOVE = 2, INF_UP = 3 };                 /* same values as the touch ring's TOUCH_DOWN, MOVE and UP */
enum { DRAG_NONE, DRAG_KNOB, DRAG_LIST };
#define MUSIC_TRACKS 12

/* the attitude application's data (attitude_ui.h): simulated for now */
typedef struct { int mode; double pitch, roll, heading, a_lat, a_long; } att_state_t;      /* mode 0 = aircraft, 1 = raw; degrees; g */

typedef struct {
    double time_s;                         /* seconds since the program started: drives the animations */
    int touch_x, touch_y, touch_down;      /* the last touch, drawn as a small ring */
    unsigned long events, dropped;         /* events parsed, events the host dropped (ring full): kept for the program's log */
    int cur;                               /* the application shown, -1 = the home screen */
    int open[APP_COUNT];                   /* 1 = running (listed under "open applications") */
    int switcher;                          /* 1 = the list of open applications is shown */
    double volume;                         /* 0..1, the knob */
    int hazard_on;                         /* shown only; nothing is sent */
    int playing, track;                    /* music: playing or paused, the selected track */
    double scroll;                         /* music: the list's scroll offset in pixels */
    double level;                          /* music: the animation's strength, 0..1, rises while playing and decays when paused */
    att_state_t att;                       /* the attitude application */
    int drag, drag_y0, drag_moved; double drag_scroll0;      /* a drag in progress */
} info_state_t;

/* ---- geometry ---- */
#define IN_W 1280
#define IN_H 800
#define COL_W 120                          /* the constant column: x 0 to 119 */
#define BAR_Y 700                          /* the application bar: y 700 to 799, x 120 to 1279 */
#define AREA_X COL_W
#define AREA_W (IN_W - COL_W)
#define KNOB_CX 60
#define KNOB_CY 78
#define KNOB_SWEEP0 135.0                  /* the knob's scale starts at the bottom left and sweeps 270 degrees clockwise */
#define KNOB_SWEEP 270.0
static const int COL_ICON_Y[3] = { 234, 389, 545 };              /* home, back, open applications: centres, spaced evenly with the knob (y 78) and the hazard button (y 700): 155.5 px apart */
#define HAZ_CY 700
#define LIST_X 150
#define LIST_Y 90
#define LIST_W 490
#define LIST_H 550
#define ITEM_H 92
#define VIS_X 680
#define VIS_Y 90
#define VIS_W 570
#define VIS_H 400
#define PLAY_CX 1190
#define PLAY_CY 580

#define IN_BG     RGB(18, 22, 34)
#define IN_COL    RGB(12, 15, 24)
#define IN_PANEL  RGB(34, 42, 62)
#define IN_PANEL2 RGB(26, 32, 48)
#define IN_SEL    RGB(40, 120, 220)
#define IN_TEXT   RGB(235, 240, 250)
#define IN_DIM    RGB(120, 130, 155)
#define IN_ACCENT RGB(255, 190, 60)
#define IN_RED    RGB(214, 36, 36)

static const char *const APP_NAMES[APP_COUNT] = { "Music", "Attitude", "Navigation", "Climate", "Phone", "Settings" };

/* fonts: Roboto, baked once by info_init() (call it before info_bg or info_dyn) */
static font_t INF_TITLE, INF_ITEM, INF_LABEL, INF_SUB, INF_NOTE, INF_NUM;
static inline void info_fonts_init(void) {
    font_bake(&INF_TITLE, roboto_medium, 38); font_bake(&INF_ITEM, roboto_medium, 30); font_bake(&INF_LABEL, roboto_medium, 22);
    font_bake(&INF_SUB, roboto_regular, 20);  font_bake(&INF_NOTE, roboto_regular, 18); font_bake(&INF_NUM, roboto_medium, 44);
}

/* ---- helpers ---- */
static inline double in_clamp(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline int in_inside(int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; }
static inline double in_max_scroll(void) { double m = MUSIC_TRACKS * ITEM_H - LIST_H; return m > 0 ? m : 0; }
static inline int in_slot_x(int i) { return AREA_X + AREA_W * i / APP_COUNT; }
static inline int in_slot_w(void) { return AREA_W / APP_COUNT; }
static inline int in_switch_card_x(int k) { return AREA_X + 60 + k * 290; }          /* k-th card of the open-applications list */
#define SWITCH_CARD_W 260
#define SWITCH_CARD_H 170
#define SWITCH_CARD_Y 230

/* a ring without an angle limit: only the pixels of the ring itself are visited, so it is cheap to draw every frame */
static inline void in_aaring_full(fb_t *f, float cx, float cy, float r0, float r1, uint32_t c, float alpha) {
    int y0 = (int)floorf(cy - r1 - 1), y1 = (int)ceilf(cy + r1 + 1);
    for (int y = y0; y <= y1; y++) {
        float dy = y + 0.5f - cy, o2 = (r1 + 1) * (r1 + 1) - dy * dy; if (o2 <= 0) continue;
        float ox = sqrtf(o2), i2 = (r0 - 1) * (r0 - 1) - dy * dy, ix = i2 > 0 ? sqrtf(i2) : 0;
        for (int side = 0; side < 2; side++) {                    /* the left part of the row, then the right part */
            int xa, xb;
            if (ix == 0) { xa = (int)floorf(cx - ox); xb = (int)ceilf(cx + ox); }                      /* no hole on this row: one span */
            else { xa = (int)floorf(side ? cx + ix : cx - ox); xb = (int)ceilf(side ? cx + ox : cx - ix); }
            for (int x = xa; x <= xb; x++) {
                float dx = x + 0.5f - cx, d = sqrtf(dx * dx + dy * dy);
                fb_blend(f, x, y, c, fb_clamp01(d - r0 + 0.5f) * fb_clamp01(r1 - d + 0.5f) * alpha);
            }
            if (ix == 0) break;
        }
    }
}
static inline void in_outline(fb_t *f, float x0, float y0, float x1, float y1, float w, uint32_t c) {
    fb_aaline(f, x0, y0, x1, y0, w, c, 1); fb_aaline(f, x1, y0, x1, y1, w, c, 1); fb_aaline(f, x1, y1, x0, y1, w, c, 1); fb_aaline(f, x0, y1, x0, y0, w, c, 1);
}
/* the colour of the knob's ring: green when low, yellow in the middle, red towards the maximum */
static inline uint32_t in_level_colour(double v) {
    double r0 = 60, g0 = 200, b0 = 90, r1 = 255, g1 = 196, b1 = 0, r2 = 230, g2 = 50, b2 = 40, k;
    if (v < 0.6) { k = v / 0.6; return RGB((int)(r0 + (r1 - r0) * k), (int)(g0 + (g1 - g0) * k), (int)(b0 + (b1 - b0) * k)); }
    k = (v - 0.6) / 0.4; return RGB((int)(r1 + (r2 - r1) * k), (int)(g1 + (g2 - g1) * k), (int)(b1 + (b2 - b1) * k));
}

#include "attitude_ui.h"

/* Everything that is made once: the fonts and the static part of the attitude dials. Call before info_bg() and info_dyn(). */
static inline void info_init(void) { info_fonts_init(); att_raw_prepare(); }

/* ---- touch ---- */
static inline double in_knob_value(int x, int y) {
    double ang = atan2(y - KNOB_CY, x - KNOB_CX) * 180.0 / M_PI - KNOB_SWEEP0;
    while (ang < 0) ang += 360;
    if (ang > KNOB_SWEEP) ang = ang > KNOB_SWEEP + (360 - KNOB_SWEEP) / 2 ? 0 : KNOB_SWEEP;     /* in the gap at the bottom: the nearer end */
    return ang / KNOB_SWEEP;
}
static inline void info_open(info_state_t *s, int app) { s->open[app] = 1; s->cur = app; s->switcher = 0; }

/* One touch event (state INF_DOWN, INF_MOVE or INF_UP at x, y in frame pixels). Buttons act when the finger goes down, like a press;
 * the music list scrolls with a drag, and a touch that did not move selects the track under it when the finger comes up. */
static inline void info_touch(info_state_t *s, int x, int y, int state) {
    s->touch_x = x; s->touch_y = y; s->touch_down = state != INF_UP;
    if (state == INF_DOWN) {
        s->drag = DRAG_NONE;
        if (x < COL_W) {                                                           /* the constant column */
            if (hypot(x - KNOB_CX, y - KNOB_CY) < 62) { s->drag = DRAG_KNOB; s->volume = in_knob_value(x, y); }
            else if (hypot(x - 60, y - HAZ_CY) < 52) s->hazard_on = !s->hazard_on;
            else if (in_inside(x, y, 0, COL_ICON_Y[0] - 50, COL_W, 100)) { s->cur = -1; s->switcher = 0; }                     /* home */
            else if (in_inside(x, y, 0, COL_ICON_Y[1] - 50, COL_W, 100)) { if (s->switcher) s->switcher = 0; else s->cur = -1; }   /* back */
            else if (in_inside(x, y, 0, COL_ICON_Y[2] - 50, COL_W, 100)) s->switcher = !s->switcher;                              /* open applications */
        } else if (y >= BAR_Y) {                                                   /* the application bar */
            for (int i = 0; i < APP_COUNT; i++) if (in_inside(x, y, in_slot_x(i), BAR_Y, in_slot_w(), IN_H - BAR_Y)) info_open(s, i);
        } else if (s->switcher) {                                                  /* a card of the open-applications list, or its close mark */
            int k = 0;
            for (int i = 0; i < APP_COUNT; i++) if (s->open[i]) {
                int cx = in_switch_card_x(k++);
                if (hypot(x - (cx + SWITCH_CARD_W - 28), y - (SWITCH_CARD_Y + 28)) < 24) { s->open[i] = 0; if (s->cur == i) s->cur = -1; break; }
                if (in_inside(x, y, cx, SWITCH_CARD_Y, SWITCH_CARD_W, SWITCH_CARD_H)) { s->cur = i; s->switcher = 0; break; }
            }
        } else if (s->cur == APP_ATTITUDE) {
            if (in_inside(x, y, ATT_TOG_X, ATT_TOG_Y, ATT_TOG_W, ATT_TOG_H)) s->att.mode = x >= ATT_TOG_X + ATT_TOG_W / 2;      /* the left half: aircraft, the right half: raw */
        } else if (s->cur == APP_MUSIC) {
            if (hypot(x - PLAY_CX, y - PLAY_CY) < 48) s->playing = !s->playing;
            else if (in_inside(x, y, LIST_X, LIST_Y, LIST_W, LIST_H)) { s->drag = DRAG_LIST; s->drag_y0 = y; s->drag_scroll0 = s->scroll; s->drag_moved = 0; }
        }
    } else if (state == INF_MOVE) {
        if (s->drag == DRAG_KNOB) s->volume = in_knob_value(x, y);
        else if (s->drag == DRAG_LIST) {
            if (abs(y - s->drag_y0) > 14) s->drag_moved = 1;
            if (s->drag_moved) s->scroll = in_clamp(s->drag_scroll0 - (y - s->drag_y0), 0, in_max_scroll());
        }
    } else if (state == INF_UP) {
        if (s->drag == DRAG_LIST && !s->drag_moved) {
            int i = (int)((s->drag_y0 - LIST_Y + s->scroll) / ITEM_H);
            if (i >= 0 && i < MUSIC_TRACKS) { s->track = i; s->playing = 1; }
        }
        s->drag = DRAG_NONE;
    }
}

/* Advance the animations: `now_s` is the time since the program started, `dt` the time since the last call. */
static inline void info_tick(info_state_t *s, double now_s, double dt) {
    s->time_s = now_s;
    att_simulate(&s->att, now_s);                                                          /* until a sensor is connected */
    s->level = in_clamp(s->level + (s->playing ? 1 : -1) * dt * 2.5, 0, 1);              /* the animation swells and settles in about 0.4 s */
}

/* ---- pictograms of the column (white outlines) ---- */
static inline void in_icon_home(fb_t *f, int cx, int cy, uint32_t c) {
    fb_aaline(f, cx - 26, cy - 2, cx, cy - 26, 3, c, 1); fb_aaline(f, cx, cy - 26, cx + 26, cy - 2, 3, c, 1);
    fb_aaline(f, cx - 18, cy - 8, cx - 18, cy + 22, 3, c, 1); fb_aaline(f, cx + 18, cy - 8, cx + 18, cy + 22, 3, c, 1);
    fb_aaline(f, cx - 18, cy + 22, cx + 18, cy + 22, 3, c, 1); fb_aaline(f, cx - 6, cy + 22, cx - 6, cy + 8, 3, c, 1);
    fb_aaline(f, cx + 6, cy + 22, cx + 6, cy + 8, 3, c, 1); fb_aaline(f, cx - 6, cy + 8, cx + 6, cy + 8, 3, c, 1);
}
static inline void in_icon_back(fb_t *f, int cx, int cy, uint32_t c) {
    fb_aaline(f, cx + 22, cy, cx - 22, cy, 3, c, 1); fb_aaline(f, cx - 22, cy, cx - 4, cy - 18, 3, c, 1); fb_aaline(f, cx - 22, cy, cx - 4, cy + 18, 3, c, 1);
}
static inline void in_icon_apps(fb_t *f, int cx, int cy, uint32_t c) {
    in_outline(f, cx - 24, cy - 12, cx + 6, cy + 18, 3, c); in_outline(f, cx - 6, cy - 22, cx + 24, cy + 8, 3, c);
}
static inline void in_icon_hazard(fb_t *f, int cx, int cy, uint32_t c) {
    for (int k = 0; k < 2; k++) {
        float s = k ? 0.5f : 1.0f, yo = k ? 5.0f : 0.0f;
        fb_aaline(f, cx, cy - 22 * s + yo, cx - 25 * s, cy + 16 * s + yo, 3, c, 1); fb_aaline(f, cx - 25 * s, cy + 16 * s + yo, cx + 25 * s, cy + 16 * s + yo, 3, c, 1);
        fb_aaline(f, cx + 25 * s, cy + 16 * s + yo, cx, cy - 22 * s + yo, 3, c, 1);
    }
}

/* ---- the static picture ---- */
static inline void info_bg(fb_t *f) {
    fb_clear(f, IN_BG);
    fb_rect(f, 0, 0, COL_W, IN_H, IN_COL); fb_rect(f, COL_W - 2, 0, 2, IN_H, IN_PANEL);
    in_icon_home(f, 60, COL_ICON_Y[0], IN_TEXT); in_icon_back(f, 60, COL_ICON_Y[1], IN_TEXT); in_icon_apps(f, 60, COL_ICON_Y[2], IN_TEXT);
    fb_rect(f, AREA_X, BAR_Y, AREA_W, IN_H - BAR_Y, IN_COL);
    for (int i = 0; i < APP_COUNT; i++) {                                  /* labelled placeholders for the application icons */
        int x = in_slot_x(i) + 14, y = BAR_Y + 14, w = in_slot_w() - 28, h = IN_H - BAR_Y - 28;
        fb_rect(f, x, y, w, h, IN_PANEL2); fb_frame(f, x, y, w, h, 2, IN_PANEL);
        font_text_center(f, &INF_LABEL, x + w / 2, y + h / 2, IN_TEXT, APP_NAMES[i]);
    }
}

/* ---- the parts that change ---- */
static inline void in_draw_column(fb_t *f, const info_state_t *s) {
    double v = s->volume, ang = KNOB_SWEEP0 + KNOB_SWEEP * v;
    fb_aaring(f, KNOB_CX, KNOB_CY, 42, 48, KNOB_SWEEP0, KNOB_SWEEP0 + KNOB_SWEEP, IN_PANEL, 1.0f);       /* the scale, then the level on it */
    if (v > 0.004) fb_aaring(f, KNOB_CX, KNOB_CY, 42, 48, KNOB_SWEEP0, ang, in_level_colour(v), 1);
    fb_aadisc(f, KNOB_CX, KNOB_CY, 36, RGB(78, 84, 100), 1); fb_aadisc(f, KNOB_CX, KNOB_CY, 33, RGB(46, 50, 62), 1); fb_aadisc(f, KNOB_CX, KNOB_CY, 27, RGB(56, 61, 75), 1);
    fb_aaline(f, KNOB_CX + (float)(10 * cos(ang * M_PI / 180)), KNOB_CY + (float)(10 * sin(ang * M_PI / 180)),
              KNOB_CX + (float)(26 * cos(ang * M_PI / 180)), KNOB_CY + (float)(26 * sin(ang * M_PI / 180)), 4, IN_TEXT, 1);
    char b[16]; snprintf(b, sizeof b, "%d", (int)(v * 100 + 0.5));
    font_text_center(f, &INF_SUB, KNOB_CX, KNOB_CY + 68, IN_DIM, b);

    if (s->cur < 0 && !s->switcher) fb_aadisc(f, 60, COL_ICON_Y[0], 46, IN_TEXT, 0.14f);               /* which of the three is active */
    if (s->switcher) fb_aadisc(f, 60, COL_ICON_Y[2], 46, IN_TEXT, 0.14f);
    int flash = s->hazard_on && ((int)(s->time_s * 2)) % 2 == 0;                                       /* hazard: red; flashes when on */
    fb_aadisc(f, 60, HAZ_CY, 46, s->hazard_on ? (flash ? RGB(255, 70, 70) : RGB(150, 20, 20)) : IN_RED, 1);
    in_icon_hazard(f, 60, HAZ_CY, RGB(255, 255, 255));
}

static inline void in_draw_bar(fb_t *f, const info_state_t *s) {
    for (int i = 0; i < APP_COUNT; i++) {
        int x = in_slot_x(i) + 14, y = BAR_Y + 14, w = in_slot_w() - 28, h = IN_H - BAR_Y - 28;
        if (s->cur == i) fb_frame(f, x, y, w, h, 3, IN_SEL);
        if (s->open[i]) fb_rect(f, x + w / 2 - 14, y + h - 8, 28, 4, s->cur == i ? IN_SEL : IN_DIM);          /* a mark under an open application */
    }
}

static inline void in_title(fb_t *f, const char *t) { font_text(f, &INF_TITLE, AREA_X + 30, 56, IN_TEXT, t); }

static inline void in_draw_home(fb_t *f, const info_state_t *s) {
    float cx = AREA_X + AREA_W / 2, cy = 330;                                  /* a small animation: rings that grow and fade */
    for (int i = 0; i < 5; i++) {
        double p = fmod(s->time_s * 0.35 + i * 0.2, 1.0);
        in_aaring_full(f, cx, cy, (float)(40 + 230 * p), (float)(43 + 230 * p), IN_SEL, (float)(0.85 * (1 - p)));
    }
    font_text_center(f, &INF_TITLE, cx, cy, IN_TEXT, "SDV demonstrator");
    font_text_center(f, &INF_SUB, cx, cy + 40, IN_DIM, "home screen: a placeholder for an image or an animation");
}

static inline void in_draw_music(fb_t *f, const info_state_t *s) {
    char b[48];
    fb_rect(f, LIST_X, LIST_Y, LIST_W, LIST_H, IN_PANEL2);
    for (int i = 0; i < MUSIC_TRACKS; i++) {
        int y = LIST_Y + (int)(i * ITEM_H - s->scroll);
        if (y + ITEM_H < LIST_Y || y > LIST_Y + LIST_H) continue;
        int sel = i == s->track;
        fb_rect(f, LIST_X, y, LIST_W, ITEM_H - 2, sel ? IN_PANEL : IN_PANEL2);
        if (sel) fb_rect(f, LIST_X, y, 6, ITEM_H - 2, IN_ACCENT);
        if (sel && s->playing) fb_aatri(f, LIST_X + 26, y + ITEM_H / 2 - 12, LIST_X + 26, y + ITEM_H / 2 + 10, LIST_X + 44, y + ITEM_H / 2 - 1, IN_ACCENT, 1);
        snprintf(b, sizeof b, "Track %02d", i + 1);
        font_text(f, &INF_ITEM, LIST_X + 64, y + 42, sel ? IN_TEXT : RGB(200, 208, 225), b);
        font_text(f, &INF_SUB, LIST_X + 64, y + 72, IN_DIM, "placeholder");
        snprintf(b, sizeof b, "%d:%02d", 2 + (i * 7) % 3, (i * 17) % 60);
        font_text(f, &INF_SUB, LIST_X + LIST_W - 24 - font_width(&INF_SUB, b), y + 42, IN_DIM, b);
    }
    fb_rect(f, LIST_X, 0, LIST_W, LIST_Y, IN_BG); fb_rect(f, LIST_X, LIST_Y + LIST_H, LIST_W, BAR_Y - LIST_Y - LIST_H, IN_BG);      /* hides what the scroll pushed outside the list */
    if (in_max_scroll() > 0) {                                                                                                        /* the scroll bar */
        int th = (int)(LIST_H * LIST_H / (MUSIC_TRACKS * (double)ITEM_H)), ty = LIST_Y + (int)((LIST_H - th) * s->scroll / in_max_scroll());
        fb_rect(f, LIST_X + LIST_W - 6, ty, 4, th, IN_DIM);
    }
    in_title(f, "Music");

    fb_rect(f, VIS_X, VIS_Y, VIS_W, VIS_H, IN_PANEL2);                         /* the animation: bars that dance when playing */
    int n = 28, bw = (VIS_W - 40) / n;
    for (int i = 0; i < n; i++) {
        double t = s->time_s, k = i / (double)(n - 1);
        double m = 0.5 + 0.5 * sin(t * 2.3 + i * 0.7) * sin(t * 1.1 + i * 0.31) + 0.25 * sin(t * 4.1 - i * 0.9);
        double h = 6 + (VIS_H - 60) * in_clamp(m * (1.0 - 0.45 * k) * s->level, 0, 1);
        uint32_t c = RGB((int)(40 + 215 * k), (int)(120 + 70 * (1 - fabs(2 * k - 1))), (int)(220 - 160 * k));
        fb_rect(f, VIS_X + 20 + i * bw + 2, VIS_Y + VIS_H - 20 - (int)h, bw - 4, (int)h, c);
    }
    snprintf(b, sizeof b, "Track %02d", s->track + 1);
    font_text(f, &INF_ITEM, VIS_X, 548, IN_TEXT, b);
    font_text(f, &INF_SUB, VIS_X, 578, IN_DIM, s->playing ? "playing (made-up animation, no sound yet)" : "paused");
    fb_aadisc(f, PLAY_CX, PLAY_CY, 44, IN_SEL, 1);
    if (s->playing) { fb_rect(f, PLAY_CX - 14, PLAY_CY - 16, 8, 32, IN_TEXT); fb_rect(f, PLAY_CX + 6, PLAY_CY - 16, 8, 32, IN_TEXT); }
    else fb_aatri(f, PLAY_CX - 12, PLAY_CY - 18, PLAY_CX - 12, PLAY_CY + 18, PLAY_CX + 18, PLAY_CY, IN_TEXT, 1);
}

static inline void in_draw_placeholder(fb_t *f, int app) {
    char b[80];
    in_title(f, APP_NAMES[app]);
    snprintf(b, sizeof b, "%s: a placeholder, not built yet", APP_NAMES[app]);
    font_text_center(f, &INF_ITEM, AREA_X + AREA_W / 2, 330, IN_DIM, b);
}

static inline void in_draw_switcher(fb_t *f, const info_state_t *s) {
    fb_rect(f, AREA_X, 0, AREA_W, BAR_Y, IN_BG);
    in_title(f, "Open applications");
    int k = 0;
    for (int i = 0; i < APP_COUNT; i++) if (s->open[i]) {
        int x = in_switch_card_x(k++);
        fb_rect(f, x, SWITCH_CARD_Y, SWITCH_CARD_W, SWITCH_CARD_H, IN_PANEL); fb_frame(f, x, SWITCH_CARD_Y, SWITCH_CARD_W, SWITCH_CARD_H, 3, s->cur == i ? IN_SEL : IN_DIM);
        font_text_center(f, &INF_ITEM, x + SWITCH_CARD_W / 2, SWITCH_CARD_Y + SWITCH_CARD_H / 2 + 10, IN_TEXT, APP_NAMES[i]);
        int mx = x + SWITCH_CARD_W - 28, my = SWITCH_CARD_Y + 28;                                          /* the close mark */
        fb_aaline(f, mx - 8, my - 8, mx + 8, my + 8, 3, IN_DIM, 1); fb_aaline(f, mx - 8, my + 8, mx + 8, my - 8, 3, IN_DIM, 1);
    }
    if (!k) font_text_center(f, &INF_ITEM, AREA_X + AREA_W / 2, 330, IN_DIM, "no applications open");
}

/* Draw the frame: `f` must already hold a copy of the picture made by info_bg(). */
static inline void info_dyn(fb_t *f, const info_state_t *s) {
    if (s->switcher) in_draw_switcher(f, s);
    else if (s->cur == APP_MUSIC) in_draw_music(f, s);
    else if (s->cur == APP_ATTITUDE) att_draw(f, &s->att);
    else if (s->cur >= 0) in_draw_placeholder(f, s->cur);
    else in_draw_home(f, s);
    in_draw_bar(f, s); in_draw_column(f, s);
    if (s->touch_down) in_aaring_full(f, s->touch_x, s->touch_y, 14, 17, IN_ACCENT, 0.9f);                 /* the touch, as Linux parsed it */
}
#endif
