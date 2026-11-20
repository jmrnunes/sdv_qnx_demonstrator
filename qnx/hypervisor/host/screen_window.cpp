/* See screen_window.hpp. */
#include "screen_window.hpp"

#include <cerrno>
#include <cstring>
#include <iostream>
#include <vector>

namespace sdv::host {

namespace {

/* True if the Screen call succeeded; otherwise says which call failed and why. */
bool ok(int result, const char* what)
{
    if (result != 0) {
        std::cerr << what << ": " << std::strerror(errno) << '\n';
    }
    return result == 0;
}

}  // namespace

ScreenWindow::~ScreenWindow()
{
    if (window_ != nullptr) {
        static_cast<void>(screen_destroy_window(window_));
    }
    if (context_ != nullptr) {
        static_cast<void>(screen_destroy_context(context_));
    }
}

bool ScreenWindow::open(int displayIndex, int requestedWidth, int requestedHeight)
{
    width_ = requestedWidth;
    height_ = requestedHeight;
    if (!ok(screen_create_context(&context_, SCREEN_APPLICATION_CONTEXT), "screen_create_context")) {
        return false;
    }
    int displayCount = 0;
    if (!ok(screen_get_context_property_iv(context_, SCREEN_PROPERTY_DISPLAY_COUNT, &displayCount), "display count")) {
        return false;
    }
    if ((displayIndex < 0) || (displayIndex >= displayCount)) {
        std::cerr << "display " << displayIndex << ": Screen has " << displayCount << '\n';
        return false;
    }
    std::vector<void*> displays(static_cast<std::size_t>(displayCount), nullptr);
    if (!ok(screen_get_context_property_pv(context_, SCREEN_PROPERTY_DISPLAYS, displays.data()), "displays")) {
        return false;
    }
    if ((requestedWidth <= 0) || (requestedHeight <= 0)) {   // as large as the display
        std::array<int, 2> displaySize{{0, 0}};
        if (!ok(screen_get_display_property_iv(static_cast<screen_display_t>(displays[static_cast<std::size_t>(displayIndex)]), SCREEN_PROPERTY_SIZE, displaySize.data()), "display size")) {
            return false;
        }
        width_ = displaySize[0];
        height_ = displaySize[1];
    }
    if (!ok(screen_create_window(&window_, context_), "screen_create_window")) {
        return false;
    }
    int format = SCREEN_FORMAT_RGBA8888;
    int usage = SCREEN_USAGE_WRITE;
    std::array<int, 2> size{{width_, height_}};
    std::array<int, 2> position{{0, 0}};
    void* display = displays[static_cast<std::size_t>(displayIndex)];
    const bool created = ok(screen_set_window_property_pv(window_, SCREEN_PROPERTY_DISPLAY, &display), "window display")
        && ok(screen_set_window_property_iv(window_, SCREEN_PROPERTY_FORMAT, &format), "window format")
        && ok(screen_set_window_property_iv(window_, SCREEN_PROPERTY_USAGE, &usage), "window usage")
        && ok(screen_set_window_property_iv(window_, SCREEN_PROPERTY_BUFFER_SIZE, size.data()), "window buffer size")
        && ok(screen_set_window_property_iv(window_, SCREEN_PROPERTY_SIZE, size.data()), "window size")
        && ok(screen_set_window_property_iv(window_, SCREEN_PROPERTY_POSITION, position.data()), "window position")
        && ok(screen_create_window_buffers(window_, 2), "window buffers");
    if (!created) {
        return false;
    }
    std::array<void*, 2> handles{{nullptr, nullptr}};
    if (!ok(screen_get_window_property_pv(window_, SCREEN_PROPERTY_RENDER_BUFFERS, handles.data()), "render buffers")) {
        return false;
    }
    for (std::size_t i = 0; i < 2U; ++i) {
        buffers_[i] = static_cast<screen_buffer_t>(handles[i]);
        void* pointer = nullptr;
        if (!ok(screen_get_buffer_property_pv(buffers_[i], SCREEN_PROPERTY_POINTER, &pointer), "buffer pointer")
            || !ok(screen_get_buffer_property_iv(buffers_[i], SCREEN_PROPERTY_STRIDE, &strides_[i]), "buffer stride")) {
            return false;
        }
        pointers_[i] = static_cast<std::uint8_t*>(pointer);
    }
    return true;
}

void ScreenWindow::copyIn(const std::uint32_t* pixels, int stride) noexcept
{
    const std::size_t b = static_cast<std::size_t>(next_);
    for (int y = 0; y < height_; ++y) {
        std::memcpy(pointers_[b] + (static_cast<std::size_t>(y) * static_cast<std::size_t>(strides_[b])),
                    pixels + (static_cast<std::size_t>(y) * static_cast<std::size_t>(stride)), static_cast<std::size_t>(width_) * 4U);
    }
}

bool ScreenWindow::show()
{
    const std::size_t b = static_cast<std::size_t>(next_);
    const bool posted = ok(screen_post_window(window_, buffers_[b], 0, nullptr, 0), "screen_post_window");
    next_ ^= 1;
    return posted;
}

bool ScreenWindow::post(const std::uint32_t* pixels, int stride)
{
    copyIn(pixels, stride);
    return show();
}

}  // namespace sdv::host
