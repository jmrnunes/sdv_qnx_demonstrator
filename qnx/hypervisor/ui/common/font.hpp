/* Smooth text for the Linux guest's user interface (C++17, docs/studies/S12): the glyphs of a TrueType font are drawn once at
 * start-up into a coverage atlas (stb_truetype, third_party) and then drawn into a Canvas with smooth edges. Latin-1 text. */
#ifndef SDV_GUEST_FONT_HPP
#define SDV_GUEST_FONT_HPP
#include <array>
#include <cstddef>
#include <vector>

#include "canvas.hpp"

extern "C" {
#include "../third_party/stb_truetype.h"
}

namespace sdv::ui {

class Font {
public:
    static constexpr int kFirst = 32;     // the characters 32 to 255 are in the atlas
    static constexpr int kCount = 224;
    static constexpr float kCapHeight = 0.711F;   // Roboto's capital height as a fraction of the pixel size

    /* Bake `ttf` at `pixels` pixels tall into an atlas that is just large enough. Returns false if no atlas up to 2048 pixels fits. */
    bool bake(const unsigned char* ttf, float pixels);

    float width(const char* text) const noexcept;
    /* Draw with the left end at x and the baseline at y; returns the width. */
    float draw(const Canvas& canvas, float x, float y, Colour colour, const char* text) const noexcept;
    /* Centred on cx, and on cy for capital letters and digits. */
    void drawCentered(const Canvas& canvas, float cx, float cy, Colour colour, const char* text) const noexcept;

private:
    std::vector<unsigned char> atlas_;
    int side_{0};
    float pixels_{0.0F};
    std::array<stbtt_bakedchar, kCount> glyphs_{};
};

}  // namespace sdv::ui
#endif
