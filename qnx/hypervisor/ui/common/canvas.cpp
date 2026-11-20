/* See canvas.hpp. The algorithms are those of ../ui_draw.h, written again in C++ with explicit conversions. */
#include "canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace sdv::ui {

namespace {

constexpr float kDegreesPerRadian = 57.2957795F;

float clamp01(float v) noexcept
{
    float result = v;
    if (v < 0.0F) {
        result = 0.0F;
    } else if (v > 1.0F) {
        result = 1.0F;
    } else {
        // in range: unchanged
    }
    return result;
}

}  // namespace

Canvas::Canvas(std::uint32_t* pixels, int width, int height, int stride) noexcept
    : pixels_(pixels), width_(width), height_(height), stride_(stride)
{
}

std::uint32_t* Canvas::row(int y) const noexcept
{
    return pixels_ + (static_cast<std::ptrdiff_t>(y) * static_cast<std::ptrdiff_t>(stride_));
}

Canvas Canvas::window(int x, int y, int w, int h) const noexcept
{
    return Canvas(row(y) + x, w, h, stride_);
}

void Canvas::clear(Colour colour) const noexcept
{
    for (int y = 0; y < height_; ++y) {
        std::uint32_t* const line_start = row(y);
        std::fill(line_start, line_start + width_, colour);
    }
}

void Canvas::rect(int x, int y, int w, int h, Colour colour) const noexcept
{
    int left = x;
    int top = y;
    int cols = w;
    int rows = h;
    if (left < 0) {
        cols += left;
        left = 0;
    }
    if (top < 0) {
        rows += top;
        top = 0;
    }
    cols = std::min(cols, width_ - left);
    rows = std::min(rows, height_ - top);
    for (int j = 0; j < rows; ++j) {
        std::uint32_t* const line_start = row(top + j) + left;
        for (int i = 0; i < cols; ++i) {
            line_start[i] = colour;
        }
    }
}

void Canvas::frame(int x, int y, int w, int h, int thickness, Colour colour) const noexcept
{
    rect(x, y, w, thickness, colour);
    rect(x, y + h - thickness, w, thickness, colour);
    rect(x, y, thickness, h, colour);
    rect(x + w - thickness, y, thickness, h, colour);
}

void Canvas::blend(int x, int y, Colour colour, float coverage) const noexcept
{
    if ((coverage <= 0.0F) || (x < 0) || (y < 0) || (x >= width_) || (y >= height_)) {
        return;
    }
    const float a = std::min(coverage, 1.0F);
    std::uint32_t* const p = row(y) + x;
    const std::uint32_t d = *p;
    const int dr = static_cast<int>((d >> 16U) & 255U);
    const int dg = static_cast<int>((d >> 8U) & 255U);
    const int db = static_cast<int>(d & 255U);
    const int sr = static_cast<int>((colour >> 16U) & 255U);
    const int sg = static_cast<int>((colour >> 8U) & 255U);
    const int sb = static_cast<int>(colour & 255U);
    const int r = static_cast<int>(static_cast<float>(dr) + (static_cast<float>(sr - dr) * a));
    const int g = static_cast<int>(static_cast<float>(dg) + (static_cast<float>(sg - dg) * a));
    const int b = static_cast<int>(static_cast<float>(db) + (static_cast<float>(sb - db) * a));
    *p = rgb(static_cast<std::uint32_t>(r), static_cast<std::uint32_t>(g), static_cast<std::uint32_t>(b));
}

/* A line with round ends, `width` pixels wide, smooth edges; alpha scales the whole line. */
void Canvas::line(float x0, float y0, float x1, float y1, float lineWidth, Colour colour, float alpha) const noexcept
{
    const float dx = x1 - x0;
    const float dy = y1 - y0;
    const float l2 = (dx * dx) + (dy * dy);
    const int xa = static_cast<int>(std::floor(std::min(x0, x1) - lineWidth));
    const int xb = static_cast<int>(std::ceil(std::max(x0, x1) + lineWidth));
    const int ya = static_cast<int>(std::floor(std::min(y0, y1) - lineWidth));
    const int yb = static_cast<int>(std::ceil(std::max(y0, y1) + lineWidth));
    for (int y = ya; y <= yb; ++y) {
        for (int x = xa; x <= xb; ++x) {
            const float px = static_cast<float>(x) + 0.5F;
            const float py = static_cast<float>(y) + 0.5F;
            float t = (l2 > 0.0F) ? ((((px - x0) * dx) + ((py - y0) * dy)) / l2) : 0.0F;
            t = clamp01(t);
            const float ex = (x0 + (t * dx)) - px;
            const float ey = (y0 + (t * dy)) - py;
            const float d = std::sqrt((ex * ex) + (ey * ey));
            blend(x, y, colour, clamp01(((lineWidth / 2.0F) + 0.5F) - d) * alpha);
        }
    }
}

/* A ring segment between radii r0 and r1, from angle a0 to a1 degrees (0 = right, 90 = down), smooth radial edges. */
void Canvas::ring(int cx, int cy, float r0, float r1, float a0, float a1, Colour colour, float alpha) const noexcept
{
    const int big = static_cast<int>(std::ceil(r1)) + 1;
    const float sweep = a1 - a0;
    for (int y = cy - big; y <= cy + big; ++y) {
        for (int x = cx - big; x <= cx + big; ++x) {
            const float dx = (static_cast<float>(x) + 0.5F) - static_cast<float>(cx);
            const float dy = (static_cast<float>(y) + 0.5F) - static_cast<float>(cy);
            const float d = std::sqrt((dx * dx) + (dy * dy));
            if ((d < (r0 - 1.0F)) || (d > (r1 + 1.0F))) {
                continue;
            }
            float ang = (std::atan2(dy, dx) * kDegreesPerRadian) - a0;
            while (ang < 0.0F) {
                ang += 360.0F;
            }
            if (ang > sweep) {
                continue;
            }
            blend(x, y, colour, clamp01((d - r0) + 0.5F) * clamp01((r1 - d) + 0.5F) * alpha);
        }
    }
}

void Canvas::fullRing(float cx, float cy, float r0, float r1, Colour colour, float alpha) const noexcept
{
    const int y0 = static_cast<int>(std::floor(cy - r1 - 1.0F));
    const int y1 = static_cast<int>(std::ceil(cy + r1 + 1.0F));
    for (int y = y0; y <= y1; ++y) {
        const float dy = ((static_cast<float>(y) + 0.5F) - cy);
        const float o2 = (((r1 + 1.0F) * (r1 + 1.0F)) - (dy * dy));
        if (o2 <= 0.0F) {
            continue;
        }
        const float ox = std::sqrt(o2);
        const float i2 = (((r0 - 1.0F) * (r0 - 1.0F)) - (dy * dy));
        const float ix = (i2 > 0.0F) ? std::sqrt(i2) : 0.0F;
        for (int side = 0; side < 2; ++side) {                    // the left part of the row, then the right part
            int xa = 0;
            int xb = 0;
            if (ix == 0.0F) {
                xa = static_cast<int>(std::floor(cx - ox));      // no hole on this row: one span
                xb = static_cast<int>(std::ceil(cx + ox));
            } else {
                xa = static_cast<int>(std::floor((side != 0) ? (cx + ix) : (cx - ox)));
                xb = static_cast<int>(std::ceil((side != 0) ? (cx + ox) : (cx - ix)));
            }
            for (int x = xa; x <= xb; ++x) {
                const float dx = ((static_cast<float>(x) + 0.5F) - cx);
                const float d = std::sqrt((dx * dx) + (dy * dy));
                blend(x, y, colour, clamp01((d - r0) + 0.5F) * clamp01((r1 - d) + 0.5F) * alpha);
            }
            if (ix == 0.0F) {
                break;
            }
        }
    }
}

void Canvas::disc(float cx, float cy, float r, Colour colour, float alpha) const noexcept
{
    for (int y = static_cast<int>(cy - r) - 1; y <= static_cast<int>(cy + r) + 1; ++y) {
        for (int x = static_cast<int>(cx - r) - 1; x <= static_cast<int>(cx + r) + 1; ++x) {
            const float dx = (static_cast<float>(x) + 0.5F) - cx;
            const float dy = (static_cast<float>(y) + 0.5F) - cy;
            blend(x, y, colour, clamp01((r - std::sqrt((dx * dx) + (dy * dy))) + 0.5F) * alpha);
        }
    }
}

/* A filled triangle; smooth edges from the distance to each edge. */
void Canvas::triangle(float x0, float y0, float x1, float y1, float x2, float y2, Colour colour, float alpha) const noexcept
{
    const float minx = std::min(x0, std::min(x1, x2));
    const float maxx = std::max(x0, std::max(x1, x2));
    const float miny = std::min(y0, std::min(y1, y2));
    const float maxy = std::max(y0, std::max(y1, y2));
    const float xs[3] = {x0, x1, x2};
    const float ys[3] = {y0, y1, y2};
    const float area = ((x1 - x0) * (y2 - y0)) - ((x2 - x0) * (y1 - y0));
    const float sign = (area < 0.0F) ? -1.0F : 1.0F;
    for (int y = static_cast<int>(miny) - 1; y <= static_cast<int>(maxy) + 1; ++y) {
        for (int x = static_cast<int>(minx) - 1; x <= static_cast<int>(maxx) + 1; ++x) {
            const float px = static_cast<float>(x) + 0.5F;
            const float py = static_cast<float>(y) + 0.5F;
            float cov = 1.0F;
            for (int i = 0; i < 3; ++i) {
                const int j = (i + 1) % 3;
                const float ex = xs[j] - xs[i];
                const float ey = ys[j] - ys[i];
                const float len = std::sqrt((ex * ex) + (ey * ey));
                const float dist = (sign * ((ex * (py - ys[i])) - (ey * (px - xs[i])))) / ((len > 0.0F) ? len : 1.0F);   // > 0 inside
                cov *= clamp01(dist + 0.5F);
            }
            blend(x, y, colour, cov * alpha);
        }
    }
}

}  // namespace sdv::ui
