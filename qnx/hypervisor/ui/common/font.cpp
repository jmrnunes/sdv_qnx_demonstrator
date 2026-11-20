/* See font.hpp. */
#include "font.hpp"

#include <cmath>

namespace sdv::ui {

bool Font::bake(const unsigned char* ttf, float pixels)
{
    int side = 64;
    while ((static_cast<float>(side) * static_cast<float>(side)) < (static_cast<float>(kCount) * pixels * pixels * 0.7F)) {
        side += 64;
    }
    for (; side <= 2048; side += 64) {
        atlas_.assign(static_cast<std::size_t>(side) * static_cast<std::size_t>(side), 0U);
        if (stbtt_BakeFontBitmap(ttf, 0, pixels, atlas_.data(), side, side, kFirst, kCount, glyphs_.data()) > 0) {
            side_ = side;
            pixels_ = pixels;
            return true;
        }
    }
    atlas_.clear();
    return false;
}

float Font::width(const char* text) const noexcept
{
    float w = 0.0F;
    for (const char* p = text; *p != '\0'; ++p) {
        const int c = static_cast<unsigned char>(*p);
        if (c >= kFirst) {
            w += glyphs_[static_cast<std::size_t>(c - kFirst)].xadvance;
        }
    }
    return w;
}

float Font::draw(const Canvas& canvas, float x, float y, Colour colour, const char* text) const noexcept
{
    float pen = x;
    for (const char* p = text; *p != '\0'; ++p) {
        const int c = static_cast<unsigned char>(*p);
        if (c < kFirst) {
            continue;
        }
        const stbtt_bakedchar& g = glyphs_[static_cast<std::size_t>(c - kFirst)];
        const int gx = static_cast<int>(std::floor(pen + g.xoff + 0.5F));
        const int gy = static_cast<int>(std::floor(y + g.yoff + 0.5F));
        const int gw = g.x1 - g.x0;
        const int gh = g.y1 - g.y0;
        for (int j = 0; j < gh; ++j) {
            for (int i = 0; i < gw; ++i) {
                const std::size_t at = (static_cast<std::size_t>(g.y0 + j) * static_cast<std::size_t>(side_)) + static_cast<std::size_t>(g.x0 + i);
                const unsigned char coverage = atlas_[at];
                if (coverage != 0U) {
                    canvas.blend(gx + i, gy + j, colour, static_cast<float>(coverage) / 255.0F);
                }
            }
        }
        pen += g.xadvance;
    }
    return pen - x;
}

void Font::drawCentered(const Canvas& canvas, float cx, float cy, Colour colour, const char* text) const noexcept
{
    static_cast<void>(draw(canvas, cx - (width(text) / 2.0F), cy + ((kCapHeight * pixels_) / 2.0F), colour, text));
}

}  // namespace sdv::ui
