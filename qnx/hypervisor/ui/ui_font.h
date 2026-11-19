/* Smooth text for the UI programs: glyphs of a TrueType font (Roboto, see third_party/README.md) rasterised once at start-up with
 * stb_truetype and drawn into a frame buffer with anti-aliasing. No operating-system calls (only the C library), so the same code
 * runs in the QNX cluster app, in the Linux guest and in the laptop self test. Include in exactly one source file of a program
 * (it contains the stb_truetype implementation). Latin-1 text: use "\260" for the degree sign. Written for this project (S08). */
#ifndef UI_FONT_H
#define UI_FONT_H
#include <stdlib.h>
#include "ui_draw.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#define STB_TRUETYPE_IMPLEMENTATION
#include "third_party/stb_truetype.h"
#pragma GCC diagnostic pop

#define FONT_FIRST 32
#define FONT_COUNT 224                 /* characters 32 to 255 */
#define FONT_CAP 0.711f                /* Roboto's capital height as a fraction of the pixel size */

typedef struct { unsigned char *atlas; int side; stbtt_bakedchar cd[FONT_COUNT]; float px; } font_t;

/* Bake the font at `px` pixels tall into an atlas that is just large enough. 0 = ok. */
static int font_bake(font_t *f, const unsigned char *ttf, float px)
{
    int side = 64;
    while ((float)side * side < FONT_COUNT * px * px * 0.7f) side += 64;
    for (; side <= 2048; side += 64) {
        f->atlas = calloc((size_t)side * side, 1);
        if (f->atlas && stbtt_BakeFontBitmap(ttf, 0, px, f->atlas, side, side, FONT_FIRST, FONT_COUNT, f->cd) > 0) { f->side = side; f->px = px; return 0; }
        free(f->atlas);
    }
    return -1;
}
static float font_width(const font_t *f, const char *s)
{
    float w = 0;
    for (; *s; s++) { unsigned char c = (unsigned char)*s; if (c >= FONT_FIRST) w += f->cd[c - FONT_FIRST].xadvance; }
    return w;
}
/* Draw s with its left end at x and its baseline at y; returns the width. */
static float font_text(fb_t *fb, const font_t *f, float x, float y, uint32_t color, const char *s)
{
    float pen = x;
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s; if (c < FONT_FIRST) continue;
        const stbtt_bakedchar *b = &f->cd[c - FONT_FIRST];
        int gx = (int)floorf(pen + b->xoff + 0.5f), gy = (int)floorf(y + b->yoff + 0.5f), gw = b->x1 - b->x0, gh = b->y1 - b->y0;
        for (int j = 0; j < gh; j++) for (int i = 0; i < gw; i++) {
            unsigned char cov = f->atlas[(size_t)(b->y0 + j) * f->side + b->x0 + i];
            if (cov) fb_blend(fb, gx + i, gy + j, color, cov / 255.0f);
        }
        pen += b->xadvance;
    }
    return pen - x;
}
/* Centred on cx horizontally and on cy for capital letters and digits vertically. */
static void font_text_center(fb_t *fb, const font_t *f, float cx, float cy, uint32_t color, const char *s)
{
    font_text(fb, f, cx - font_width(f, s) / 2, cy + FONT_CAP * f->px / 2, color, s);
}
#endif
