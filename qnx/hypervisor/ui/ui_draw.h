/* A tiny software renderer: rectangles, lines, arcs and text into a 32-bit frame buffer. No operating-system calls, so the
 * same code runs in the QNX cluster app, in the Linux guest and in the native self test on the laptop.
 * Written for this project (docs/studies/S06); the 5x7 font below is drawn by hand for it.
 * Pixels are 32-bit words 0xAARRGGBB (bytes in memory B, G, R, A): this is what a Screen window of format RGBA8888 shows correctly on the
 * Pi 4 panels (S08). An earlier version of this macro put red in the low byte; the panel then showed red and blue swapped. */
#ifndef UI_DRAW_H
#define UI_DRAW_H
#include <math.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>

typedef struct { uint32_t *px; int w, h, stride; } fb_t;       /* stride in pixels */

#define RGB(r, g, b) ((uint32_t)(b) | ((uint32_t)(g) << 8) | ((uint32_t)(r) << 16) | 0xff000000u)

static inline void fb_clear(fb_t *f, uint32_t c) {
    for (int y = 0; y < f->h; y++) { uint32_t *row = f->px + (size_t)y * f->stride; for (int x = 0; x < f->w; x++) row[x] = c; }
}
static inline void fb_rect(fb_t *f, int x, int y, int w, int h, uint32_t c) {
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > f->w) w = f->w - x;
    if (y + h > f->h) h = f->h - y;
    for (int j = 0; j < h; j++) { uint32_t *row = f->px + (size_t)(y + j) * f->stride + x; for (int i = 0; i < w; i++) row[i] = c; }
}
static inline void fb_frame(fb_t *f, int x, int y, int w, int h, int t, uint32_t c) {      /* outline, t pixels thick */
    fb_rect(f, x, y, w, t, c); fb_rect(f, x, y + h - t, w, t, c); fb_rect(f, x, y, t, h, c); fb_rect(f, x + w - t, y, t, h, c);
}
static inline void fb_line(fb_t *f, int x0, int y0, int x1, int y1, int t, uint32_t c) {  /* square brush of t pixels */
    int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        fb_rect(f, x0 - t / 2, y0 - t / 2, t, t, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
/* arc of a circle from angle a0 to a1 degrees (0 = right, 90 = down, as the screen's y axis points down) */
static inline void fb_arc(fb_t *f, int cx, int cy, int r, double a0, double a1, int t, uint32_t c) {
    int steps = (int)(fabs(a1 - a0) * 3.14159265 / 180.0 * r) + 2;
    for (int i = 0; i <= steps; i++) {
        double a = (a0 + (a1 - a0) * i / steps) * 3.14159265 / 180.0;
        fb_rect(f, cx + (int)lround(r * cos(a)) - t / 2, cy + (int)lround(r * sin(a)) - t / 2, t, t, c);
    }
}
static inline void fb_disc(fb_t *f, int cx, int cy, int r, uint32_t c) {
    for (int y = -r; y <= r; y++) for (int x = -r; x <= r; x++) if (x * x + y * y <= r * r) fb_rect(f, cx + x, cy + y, 1, 1, c);
}

/* 5x7 font: each glyph is 7 rows, 5 bits per row, most significant bit on the left. Lower case is drawn as upper case. */
static const uint8_t FONT5X7[][7] = {
    /* ' ' */ {0,0,0,0,0,0,0}, /* '!' */ {4,4,4,4,4,0,4}, /* '%' */ {0x18,0x19,2,4,8,0x13,3}, /* '(' */ {2,4,8,8,8,4,2},
    /* ')' */ {8,4,2,2,2,4,8}, /* '+' */ {0,4,4,0x1f,4,4,0}, /* '-' */ {0,0,0,0x1f,0,0,0}, /* '.' */ {0,0,0,0,0,0xc,0xc},
    /* '/' */ {1,1,2,4,8,0x10,0x10}, /* ':' */ {0,0xc,0xc,0,0xc,0xc,0}, /* '<' */ {1,2,4,8,4,2,1}, /* '=' */ {0,0,0x1f,0,0x1f,0,0},
    /* '>' */ {0x10,8,4,2,4,8,0x10}, /* '_' */ {0,0,0,0,0,0,0x1f},
    /* 0 */ {0xe,0x11,0x13,0x15,0x19,0x11,0xe}, /* 1 */ {4,0xc,4,4,4,4,0xe}, /* 2 */ {0xe,0x11,1,2,4,8,0x1f},
    /* 3 */ {0x1f,2,4,2,1,0x11,0xe}, /* 4 */ {2,6,0xa,0x12,0x1f,2,2}, /* 5 */ {0x1f,0x10,0x1e,1,1,0x11,0xe},
    /* 6 */ {6,8,0x10,0x1e,0x11,0x11,0xe}, /* 7 */ {0x1f,1,2,4,8,8,8}, /* 8 */ {0xe,0x11,0x11,0xe,0x11,0x11,0xe},
    /* 9 */ {0xe,0x11,0x11,0xf,1,2,0xc},
    /* A */ {0xe,0x11,0x11,0x1f,0x11,0x11,0x11}, /* B */ {0x1e,0x11,0x11,0x1e,0x11,0x11,0x1e}, /* C */ {0xe,0x11,0x10,0x10,0x10,0x11,0xe},
    /* D */ {0x1c,0x12,0x11,0x11,0x11,0x12,0x1c}, /* E */ {0x1f,0x10,0x10,0x1e,0x10,0x10,0x1f}, /* F */ {0x1f,0x10,0x10,0x1e,0x10,0x10,0x10},
    /* G */ {0xe,0x11,0x10,0x17,0x11,0x11,0xf}, /* H */ {0x11,0x11,0x11,0x1f,0x11,0x11,0x11}, /* I */ {0xe,4,4,4,4,4,0xe},
    /* J */ {7,2,2,2,2,0x12,0xc}, /* K */ {0x11,0x12,0x14,0x18,0x14,0x12,0x11}, /* L */ {0x10,0x10,0x10,0x10,0x10,0x10,0x1f},
    /* M */ {0x11,0x1b,0x15,0x15,0x11,0x11,0x11}, /* N */ {0x11,0x11,0x19,0x15,0x13,0x11,0x11}, /* O */ {0xe,0x11,0x11,0x11,0x11,0x11,0xe},
    /* P */ {0x1e,0x11,0x11,0x1e,0x10,0x10,0x10}, /* Q */ {0xe,0x11,0x11,0x11,0x15,0x12,0xd}, /* R */ {0x1e,0x11,0x11,0x1e,0x14,0x12,0x11},
    /* S */ {0xf,0x10,0x10,0xe,1,1,0x1e}, /* T */ {0x1f,4,4,4,4,4,4}, /* U */ {0x11,0x11,0x11,0x11,0x11,0x11,0xe},
    /* V */ {0x11,0x11,0x11,0x11,0x11,0xa,4}, /* W */ {0x11,0x11,0x11,0x15,0x15,0x15,0xa}, /* X */ {0x11,0x11,0xa,4,0xa,0x11,0x11},
    /* Y */ {0x11,0x11,0x11,0xa,4,4,4}, /* Z */ {0x1f,1,2,4,8,0x10,0x1f},
};
static inline const uint8_t *font_glyph(char ch) {
    static const char *order = " !%()+-./:<=>_0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
    const char *p = strchr(order, ch);
    return FONT5X7[p && ch ? (size_t)(p - order) : 0];
}
/* text at (x, y), each font pixel drawn as a scale x scale square; returns the width drawn */
static inline int fb_text(fb_t *f, int x, int y, int scale, uint32_t c, const char *s) {
    int x0 = x;
    for (; *s; s++, x += 6 * scale) {
        const uint8_t *g = font_glyph(*s);
        for (int r = 0; r < 7; r++) for (int col = 0; col < 5; col++) if (g[r] & (0x10 >> col)) fb_rect(f, x + col * scale, y + r * scale, scale, scale, c);
    }
    return x - x0;
}
static inline int text_width(int scale, const char *s) { return (int)strlen(s) * 6 * scale - scale; }
static inline void fb_text_center(fb_t *f, int cx, int y, int scale, uint32_t c, const char *s) { fb_text(f, cx - text_width(scale, s) / 2, y, scale, c, s); }
/* ---- anti-aliased primitives (slower than the ones above: use them for things drawn once, or few per frame) ---- */
static inline float fb_clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
/* blend colour c over the pixel with coverage a (0..1) */
static inline void fb_blend(fb_t *f, int x, int y, uint32_t c, float a) {
    if (a <= 0 || x < 0 || y < 0 || x >= f->w || y >= f->h) return;
    if (a > 1) a = 1;
    uint32_t *p = f->px + (size_t)y * f->stride + x, d = *p;
    int dr = (d >> 16) & 255, dg = (d >> 8) & 255, db = d & 255;                    /* 0xAARRGGBB */
    int sr = (c >> 16) & 255, sg = (c >> 8) & 255, sb = c & 255;
    int r = (int)(dr + (sr - dr) * a), g = (int)(dg + (sg - dg) * a), b = (int)(db + (sb - db) * a);
    *p = RGB(r, g, b);
}
/* line with round ends, width w pixels, smooth edges; alpha scales the whole line */
static inline void fb_aaline(fb_t *f, float x0, float y0, float x1, float y1, float w, uint32_t c, float alpha) {
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    int xa = (int)floorf((x0 < x1 ? x0 : x1) - w), xb = (int)ceilf((x0 > x1 ? x0 : x1) + w);
    int ya = (int)floorf((y0 < y1 ? y0 : y1) - w), yb = (int)ceilf((y0 > y1 ? y0 : y1) + w);
    for (int y = ya; y <= yb; y++) for (int x = xa; x <= xb; x++) {
        float px = x + 0.5f, py = y + 0.5f, t = l2 > 0 ? ((px - x0) * dx + (py - y0) * dy) / l2 : 0;
        t = fb_clamp01(t);
        float ex = x0 + t * dx - px, ey = y0 + t * dy - py, d = sqrtf(ex * ex + ey * ey);
        fb_blend(f, x, y, c, fb_clamp01(w / 2 + 0.5f - d) * alpha);
    }
}
/* ring segment between radii r0 and r1, from angle a0 to a1 degrees (0 = right, 90 = down), smooth radial edges */
static inline void fb_aaring(fb_t *f, int cx, int cy, float r0, float r1, float a0, float a1, uint32_t c, float alpha) {
    int R = (int)ceilf(r1) + 1; float sweep = a1 - a0;
    for (int y = cy - R; y <= cy + R; y++) for (int x = cx - R; x <= cx + R; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy, d = sqrtf(dx * dx + dy * dy);
        if (d < r0 - 1 || d > r1 + 1) continue;
        float ang = atan2f(dy, dx) * 57.2957795f - a0;
        while (ang < 0) ang += 360;
        if (ang > sweep) continue;
        fb_blend(f, x, y, c, fb_clamp01(d - r0 + 0.5f) * fb_clamp01(r1 - d + 0.5f) * alpha);
    }
}
static inline void fb_aadisc(fb_t *f, float cx, float cy, float r, uint32_t c, float alpha) {
    for (int y = (int)(cy - r) - 1; y <= (int)(cy + r) + 1; y++) for (int x = (int)(cx - r) - 1; x <= (int)(cx + r) + 1; x++) {
        float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
        fb_blend(f, x, y, c, fb_clamp01(r - sqrtf(dx * dx + dy * dy) + 0.5f) * alpha);
    }
}
/* filled triangle (smooth edges by 3-sample coverage along the edge distance) */
static inline void fb_aatri(fb_t *f, float x0, float y0, float x1, float y1, float x2, float y2, uint32_t c, float alpha) {
    float minx = fminf(x0, fminf(x1, x2)), maxx = fmaxf(x0, fmaxf(x1, x2)), miny = fminf(y0, fminf(y1, y2)), maxy = fmaxf(y0, fmaxf(y1, y2));
    float xs[3] = { x0, x1, x2 }, ys[3] = { y0, y1, y2 };
    float area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0), sg = area < 0 ? -1.f : 1.f;
    for (int y = (int)miny - 1; y <= (int)maxy + 1; y++) for (int x = (int)minx - 1; x <= (int)maxx + 1; x++) {
        float px = x + 0.5f, py = y + 0.5f, cov = 1;
        for (int i = 0; i < 3; i++) {
            int j = (i + 1) % 3; float ex = xs[j] - xs[i], ey = ys[j] - ys[i], len = sqrtf(ex * ex + ey * ey);
            float dist = sg * (ex * (py - ys[i]) - ey * (px - xs[i])) / (len > 0 ? len : 1);      /* > 0 inside */
            cov *= fb_clamp01(dist + 0.5f);
        }
        fb_blend(f, x, y, c, cov * alpha);
    }
}
#endif
