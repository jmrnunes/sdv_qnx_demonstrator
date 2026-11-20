/* Viewer on the QNX host for the Linux guest's frames (docs/studies/S04 step 3, S06, S07, S12; C++17): shows the frames a guest writes into
 * the shared region in a Screen window on one display, and forwards the touch on the window to the guest.
 *   shm_show <name> <display-index> <seconds, 0 = for ever> [touch-region-name]     (name without a slash; display index as Screen lists it)
 * Opens the region (layout in tests/shm_frame.h), makes a window the size of the frames on that display, and each time the guest publishes
 * a new frame copies it into a window buffer and posts it. Two window buffers are used alternately. With a touch region name, touch events
 * on the window are forwarded into that region's ring (tests/shm_touch.h), once the guest has created it (the viewer keeps trying). Prints
 * the frame rate shown and the copy and post times every 2 s. If no new frame arrives for 0.5 s (the guest is gone or hung) the window shows
 * an "unavailable" picture (dark red with a white cross) instead of the last frame, and the viewer says so with the wall-clock time; it goes
 * back to frames when they resume, also from a new region of the same name (a guest that is started again makes one). The guest is not safety
 * related, so its header is checked before it is used: the frame size must fit the region. */
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "../tests/shm_frame.h"
#include "../tests/shm_touch.h"
#include "../ui/common/parse.hpp"
#include "mapped_region.hpp"
#include "screen_touch.hpp"
#include "screen_window.hpp"

namespace {

using sdv::host::MappedRegion;
using sdv::host::ScreenTouch;
using sdv::host::ScreenWindow;

constexpr double kStaleSeconds = 0.5;
constexpr std::uint32_t kMaxFrameSide = 4096U;   // the largest frame side the viewer accepts from a guest

double steady()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double wall()
{
    return std::chrono::duration<double>(std::chrono::system_clock::now().time_since_epoch()).count();
}

void napMicroseconds(int us) { std::this_thread::sleep_for(std::chrono::microseconds(us)); }

/* The guest's frames: a region with a header and two slots of pixels. */
class FrameRegion {
public:
    /* One try: maps the region, and accepts it only if its header is there, a frame has been published and the frames fit. */
    bool tryOpen(const std::string& name)
    {
        MappedRegion r;
        if (!r.map(name, sizeof(shm_frame_hdr), true, false)) {
            return false;
        }
        shm_frame_hdr* const h = r.at<shm_frame_hdr>(0U);
        if ((h->magic != SHM_FRAME_MAGIC) || (h->latest == 0U)) {
            return false;
        }
        const std::uint32_t w = h->width;
        const std::uint32_t ht = h->height;
        const std::size_t pixels = static_cast<std::size_t>(w) * static_cast<std::size_t>(ht);
        if ((w == 0U) || (ht == 0U) || (w > kMaxFrameSide) || (ht > kMaxFrameSide) || (r.bytes() < (sdv::host::kControlPageBytes + sizeof(shm_frame_hdr) + (2U * pixels * 4U)))) {
            return false;   // the frames do not fit the region: not trusted
        }
        region_ = std::move(r);
        header_ = h;
        width_ = static_cast<int>(w);
        height_ = static_cast<int>(ht);
        slots_[0] = reinterpret_cast<const std::uint32_t*>(header_ + 1);   // deviation from rule 8.2.5: the pixels follow the header
        slots_[1] = slots_[0] + pixels;
        return true;
    }

    /* Tries `tries` times, 100 ms apart. */
    bool open(const std::string& name, int tries)
    {
        for (int i = 0; i < tries; ++i) {
            if (tryOpen(name)) {
                return true;
            }
            napMicroseconds(100000);
        }
        return false;
    }

    int width() const noexcept { return width_; }
    int height() const noexcept { return height_; }
    std::uint64_t latest() const noexcept { return header_->latest; }
    const std::uint32_t* slot(std::uint64_t frame) const noexcept { return slots_[frame & 1U]; }

private:
    MappedRegion region_;
    shm_frame_hdr* header_{nullptr};
    std::array<const std::uint32_t*, 2> slots_{{nullptr, nullptr}};
    int width_{0};
    int height_{0};
};

/* The touch ring the guest creates; touch events are pushed into it. */
class TouchRing {
public:
    bool tryOpen(const std::string& name)
    {
        MappedRegion r;
        if (!r.map(name, sizeof(shm_touch_ring), true, true)) {   // uncached: a guest reads and writes this region through a device mapping
            return false;
        }
        shm_touch_ring* const ring = r.at<shm_touch_ring>(0U);
        if (ring->magic != SHM_TOUCH_MAGIC) {
            if (!told_) {
                told_ = true;
                std::cout << "touch region " << name << " exists (" << r.bytes() << " bytes) but its ring header is not there yet (magic 0x" << std::hex << ring->magic << std::dec << ")" << std::endl;
            }
            return false;
        }
        region_ = std::move(r);
        ring_ = ring;
        return true;
    }
    bool open() const noexcept { return ring_ != nullptr; }
    void close() noexcept { ring_ = nullptr; }

    void push(std::uint32_t state, int x, int y) noexcept
    {
        const std::uint32_t h = ring_->head;
        if ((h - ring_->tail) >= SHM_TOUCH_CAP) {
            ring_->dropped = ring_->dropped + 1U;
            return;
        }
        touch_event& e = ring_->ev[h % SHM_TOUCH_CAP];
        ++seq_;
        e.seq = seq_;
        e.x = x;
        e.y = y;
        e.state = state;
        std::atomic_thread_fence(std::memory_order_seq_cst);
        ring_->head = h + 1U;
    }

private:
    MappedRegion region_;
    shm_touch_ring* ring_{nullptr};
    std::uint32_t seq_{0U};
    bool told_{false};
};

struct Options {
    std::string name;
    int display{0};
    double seconds{0.0};
    std::string touchName;
};

bool parseOptions(int argc, char** argv, Options& o)
{
    if ((argc != 4) && (argc != 5)) {
        return false;
    }
    o.name = argv[1];
    if (!sdv::ui::parseInteger(std::string_view(argv[2]), o.display) || !sdv::ui::parseDouble(argv[3], o.seconds)) {
        return false;
    }
    if (argc == 5) {
        o.touchName = argv[4];
    }
    return true;
}

/* The picture shown while no frames arrive: dark red with a white cross (the two diagonals, 8 pixels wide). */
std::vector<std::uint32_t> unavailablePicture(int w, int h)
{
    std::vector<std::uint32_t> pic(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0xff400000U);
    for (int y = 0; y < h; ++y) {
        std::uint32_t* const row = pic.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w));
        const int d = static_cast<int>((static_cast<long>(y) * w) / h);
        for (int k = -4; k < 4; ++k) {
            if (((d + k) >= 0) && ((d + k) < w)) {
                row[d + k] = 0xffffffffU;
            }
            if ((((w - 1) - d) + k >= 0) && ((((w - 1) - d) + k) < w)) {
                row[((w - 1) - d) + k] = 0xffffffffU;
            }
        }
    }
    return pic;
}

}  // namespace

int main(int argc, char** argv)
{
    Options options;
    if (!parseOptions(argc, argv, options)) {
        std::cerr << "usage: " << argv[0] << " name display-index seconds [touch-region-name]\n";
        return 2;
    }
    FrameRegion frames;
    if (!frames.open(options.name, 600)) {
        std::cout << "no region or no frame header seen" << std::endl;
        return 1;
    }
    const int w = frames.width();
    const int h = frames.height();
    std::cout << "region /" << options.name << ", frames " << w << 'x' << h << ", display " << options.display << std::endl;

    ScreenWindow window;
    if (!window.open(options.display, w, h)) {
        return 1;
    }
    const std::vector<std::uint32_t> unavailable = unavailablePicture(w, h);
    ScreenTouch screenTouch(window.context());
    const bool forwarding = !options.touchName.empty();
    if (forwarding && !screenTouch.ok()) {
        std::cerr << "screen_create_event failed\n";
        return 1;
    }
    TouchRing touchRing;
    double tTouchTry = 0.0;
    std::uint64_t touchForwarded = 0U;
    std::uint64_t touchShown = 0U;

    double tNew = steady();
    double tReopen = 0.0;
    bool stale = false;
    std::uint64_t last = 0U;
    std::uint64_t shown = 0U;
    std::uint64_t skipped = 0U;
    std::uint64_t shownWindow = 0U;
    const double t0 = steady();
    double tLog = t0;
    double copySum = 0.0;
    double copyWindow = 0.0;
    double copyMax = 0.0;
    double postSum = 0.0;
    double postWindow = 0.0;
    double postMax = 0.0;
    while ((options.seconds <= 0.0) || ((steady() - t0) < options.seconds)) {
        if (forwarding) {
            if (!touchRing.open() && ((steady() - tTouchTry) > 0.5)) {
                tTouchTry = steady();
                if (touchRing.tryOpen(options.touchName)) {
                    std::cout << "touch ring " << options.touchName << " opened" << std::endl;
                }
            }
            std::uint32_t state = 0U;
            int x = 0;
            int y = 0;
            while (screenTouch.next(state, x, y)) {
                if (state == 0U) {
                    continue;
                }
                if ((touchShown < 6U) && (state != TOUCH_MOVE)) {
                    std::cout << "touch " << ((state == TOUCH_DOWN) ? "down" : "up") << " at " << x << ',' << y << (touchRing.open() ? "" : " (no ring yet, not forwarded)") << std::endl;
                    ++touchShown;
                }
                if (touchRing.open()) {
                    touchRing.push(state, x, y);
                    ++touchForwarded;
                }
            }
        }
        const std::uint64_t n = frames.latest();
        if ((n == 0U) || (n == last)) {
            if (!stale && ((steady() - tNew) > kStaleSeconds)) {   // no new frame: show the unavailable picture
                stale = true;
                static_cast<void>(window.post(unavailable.data(), w));
                std::cout << "wall " << std::fixed << std::setprecision(3) << wall() << ": no new frame for " << std::setprecision(0) << (1000.0 * (steady() - tNew)) << " ms, showing the unavailable picture" << std::endl;
            }
            if (stale && ((steady() - tReopen) > 0.5)) {   // try the name again: a restarted guest has a new region
                tReopen = steady();
                FrameRegion again;
                /* accept only a region whose frame number differs from the last one seen, so a dead guest's old region is not taken for a new one */
                if (again.tryOpen(options.name) && (again.width() == w) && (again.height() == h) && (again.latest() != last)) {
                    frames = std::move(again);
                    last = 0U;
                    std::cout << "wall " << std::fixed << std::setprecision(3) << wall() << ": region opened again by name" << std::endl;
                    touchRing.close();   // a restarted guest makes a new touch ring too: open it again
                    tTouchTry = 0.0;
                }
            }
            napMicroseconds(1000);
            continue;
        }
        if (stale) {
            stale = false;
            std::cout << "wall " << std::fixed << std::setprecision(3) << wall() << ": frames again (frame number " << n << ")" << std::endl;
        }
        tNew = steady();
        const double c0 = steady();
        window.copyIn(frames.slot(n), w);
        const double copyTime = steady() - c0;
        const double p0 = steady();
        const bool posted = window.show();
        const double postTime = steady() - p0;
        if (!posted) {
            return 1;
        }
        copySum += copyTime;
        copyWindow += copyTime;
        copyMax = std::max(copyMax, copyTime);
        postSum += postTime;
        postWindow += postTime;
        postMax = std::max(postMax, postTime);
        if ((last != 0U) && (n > (last + 1U))) {
            skipped += n - last - 1U;
        }
        last = n;
        ++shown;
        ++shownWindow;
        const double t = steady();
        if ((t - tLog) >= 2.0) {
            std::cout << "showing " << std::fixed << std::setprecision(1) << (static_cast<double>(shownWindow) / (t - tLog)) << " fps, mean copy " << std::setprecision(2)
                      << (1000.0 * copyWindow / static_cast<double>(shownWindow)) << " ms, mean post " << (1000.0 * postWindow / static_cast<double>(shownWindow))
                      << " ms, frames skipped so far " << skipped << ", touch events forwarded " << touchForwarded << std::endl;
            tLog = t;
            shownWindow = 0U;
            copyWindow = 0.0;
            postWindow = 0.0;
        }
    }
    const double total = steady() - t0;
    std::cout << "shown " << shown << " frames in " << std::fixed << std::setprecision(1) << total << " s = " << (static_cast<double>(shown) / total) << " fps, skipped " << skipped
              << ", mean copy " << std::setprecision(2) << ((shown != 0U) ? (1000.0 * copySum / static_cast<double>(shown)) : 0.0) << " ms (longest " << (1000.0 * copyMax) << "), mean post "
              << ((shown != 0U) ? (1000.0 * postSum / static_cast<double>(shown)) : 0.0) << " ms (longest " << (1000.0 * postMax) << ")" << std::endl;
    return 0;
}
