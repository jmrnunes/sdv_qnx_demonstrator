/* Diagnostic: prints every Screen event that reaches a window on one display (docs/studies/S06; C++17, S12).
 *   touch_probe <display-index> <seconds>
 * Creates a plain window (a solid colour) on that display and prints event types and positions. Written for this project. */
#include <array>
#include <chrono>
#include <iostream>
#include <string_view>
#include <vector>

#include <screen/screen.h>

#include "../host/screen_window.hpp"
#include "../ui/common/parse.hpp"

namespace {

double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

int main(int argc, char** argv)
{
    int display = 0;
    double seconds = 0.0;
    if ((argc != 3) || !sdv::ui::parseInteger(std::string_view(argv[1]), display) || !sdv::ui::parseDouble(argv[2], seconds)) {
        std::cerr << "usage: " << argv[0] << " display-index seconds\n";
        return 2;
    }
    sdv::host::ScreenWindow window;
    if (!window.open(display, 0, 0)) {
        return 1;
    }
    std::cout << "display " << display << " size " << window.width() << 'x' << window.height() << std::endl;
    const std::vector<std::uint32_t> grey(static_cast<std::size_t>(window.width()) * static_cast<std::size_t>(window.height()), 0x60606060U);
    if (!window.post(grey.data(), window.width())) {
        return 1;
    }
    screen_event_t event = nullptr;
    if (screen_create_event(&event) != 0) {
        std::cerr << "screen_create_event failed\n";
        return 1;
    }
    const double t0 = now();
    unsigned received = 0U;
    unsigned shown = 0U;
    std::array<int, 64> counts{};
    while ((now() - t0) < seconds) {
        if (screen_get_event(window.context(), event, 100000000LL) != 0) {   // wait up to 100 ms
            continue;
        }
        int type = 0;
        static_cast<void>(screen_get_event_property_iv(event, SCREEN_PROPERTY_TYPE, &type));
        if (type == SCREEN_EVENT_NONE) {
            continue;
        }
        ++received;
        if ((type >= 0) && (type < 64)) {
            ++counts[static_cast<std::size_t>(type)];
        }
        if (shown < 40U) {
            std::array<int, 2> position{{-1, -1}};
            static_cast<void>(screen_get_event_property_iv(event, SCREEN_PROPERTY_POSITION, position.data()));
            std::cout << "event type " << type << " pos " << position[0] << ',' << position[1] << std::endl;
            ++shown;
        }
    }
    std::cout << "events received: " << received << " (types:";
    for (std::size_t i = 0; i < counts.size(); ++i) {
        if (counts[i] != 0) {
            std::cout << ' ' << i << " x" << counts[i];
        }
    }
    std::cout << ")\n(for reference: MTOUCH_TOUCH=" << SCREEN_EVENT_MTOUCH_TOUCH << " MOVE=" << SCREEN_EVENT_MTOUCH_MOVE << " RELEASE=" << SCREEN_EVENT_MTOUCH_RELEASE
              << " POINTER=" << SCREEN_EVENT_POINTER << " KEYBOARD=" << SCREEN_EVENT_KEYBOARD << ")" << std::endl;
    static_cast<void>(screen_destroy_event(event));
    return 0;
}
