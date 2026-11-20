/* A drawing surface for the Linux guest's user interface (C++17, docs/studies/S12). Written for this project.
 * Holds a view on 32-bit pixels 0xAARRGGBB (the layout the Screen window of the host shows correctly, see ../ui_draw.h) and draws
 * rectangles, smooth lines, rings, discs and triangles into it. It does not own the pixels. The drawing is the same as that of
 * ../ui_draw.h, which the cluster app (still written in C) uses until it is converted; the self test compares the two. */
#ifndef SDV_GUEST_CANVAS_HPP
#define SDV_GUEST_CANVAS_HPP
#include <cstdint>

#include "util.hpp"

namespace sdv::ui {

using Colour = std::uint32_t;

/* The pixel for a colour of 8-bit red, green and blue (opaque). */
constexpr Colour rgb(std::uint32_t red, std::uint32_t green, std::uint32_t blue) noexcept
{
    return blue | (green << 8U) | (red << 16U) | 0xff000000U;
}

class Canvas {
public:
    /* `stride` is the distance between two rows in pixels. */
    Canvas(std::uint32_t* pixels, int width, int height, int stride) noexcept;

    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    int stride() const noexcept { return stride_; }
    std::uint32_t* row(int y) const noexcept;

    /* A canvas on a part of this one: drawing outside the part is cut off. */
    Canvas window(int x, int y, int w, int h) const noexcept;

    void clear(Colour colour) const noexcept;
    void rect(int x, int y, int w, int h, Colour colour) const noexcept;
    void frame(int x, int y, int w, int h, int thickness, Colour colour) const noexcept;
    void blend(int x, int y, Colour colour, float coverage) const noexcept;
    void line(float x0, float y0, float x1, float y1, float lineWidth, Colour colour, float alpha = 1.0F) const noexcept;
    void ring(int cx, int cy, float r0, float r1, float a0, float a1, Colour colour, float alpha = 1.0F) const noexcept;
    /* A ring without an angle limit: only the pixels of the ring itself are visited, so it is cheap to draw every frame. */
    void fullRing(float cx, float cy, float r0, float r1, Colour colour, float alpha = 1.0F) const noexcept;
    void disc(float cx, float cy, float r, Colour colour, float alpha = 1.0F) const noexcept;
    void triangle(float x0, float y0, float x1, float y1, float x2, float y2, Colour colour, float alpha = 1.0F) const noexcept;

private:
    std::uint32_t* pixels_;
    int width_;
    int height_;
    int stride_;
};

}  // namespace sdv::ui
#endif
