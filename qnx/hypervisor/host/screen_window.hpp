/* A window on one display of the QNX Screen service, with two buffers shown alternately (C++17, docs/studies/S06, S12). The window is the
 * size of the picture; post() copies a finished picture into the next buffer and shows it. Screen's buffer is slow to read, so pictures are
 * drawn in ordinary memory and only written here. Used by the cluster app; the viewer for the Linux guest's frames does the same. */
#ifndef SDV_HOST_SCREEN_WINDOW_HPP
#define SDV_HOST_SCREEN_WINDOW_HPP
#include <array>
#include <cstdint>

#include <screen/screen.h>

namespace sdv::host {

class ScreenWindow {
public:
    ScreenWindow() noexcept = default;
    ~ScreenWindow();
    ScreenWindow(const ScreenWindow&) = delete;
    ScreenWindow& operator=(const ScreenWindow&) = delete;
    ScreenWindow(ScreenWindow&&) = delete;
    ScreenWindow& operator=(ScreenWindow&&) = delete;

    /* Creates the window on display `displayIndex` (as Screen lists them: 0 = 10.1 inch, 1 = 7 inch). With width and height 0 the window
     * is as large as the display. On failure prints why and returns false. */
    bool open(int displayIndex, int requestedWidth, int requestedHeight);

    /* Copy `width * height` pixels (`stride` pixels per row) into the next buffer, without showing it yet. */
    void copyIn(const std::uint32_t* pixels, int stride) noexcept;
    /* Show the buffer copyIn() filled. False if Screen refused. */
    bool show();
    /* copyIn() and show() together. */
    bool post(const std::uint32_t* pixels, int stride);

    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }

    /* The screen context, for programs that also read events from it (the viewer's touch). */
    screen_context_t context() const noexcept { return context_; }

private:
    screen_context_t context_{nullptr};
    screen_window_t window_{nullptr};
    std::array<screen_buffer_t, 2> buffers_{{nullptr, nullptr}};
    std::array<std::uint8_t*, 2> pointers_{{nullptr, nullptr}};
    std::array<int, 2> strides_{{0, 0}};
    int width_{0};
    int height_{0};
    int next_{0};
};

}  // namespace sdv::host
#endif
