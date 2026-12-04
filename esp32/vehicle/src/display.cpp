#include "display.hpp"

#include <array>
#include <cstdint>

#include "pins.hpp"

namespace sdv::vehicle {

bool lightDisplay(TwoWire& bus, bool on)
{
    // commands of the SSD1306 (the SH1106 takes the same ones, apart from its charge pump): charge pump on, all pixels lit whatever the memory holds, panel on
    static constexpr std::array<uint8_t, 4> kOn{{0x8D, 0x14, 0xA5, 0xAF}};
    static constexpr std::array<uint8_t, 4> kOff{{0xAE, 0xA4, 0xA4, 0xAE}};
    bus.beginTransmission(kDisplayAddress);
    bus.write(static_cast<uint8_t>(0x00));   // what follows are commands
    for (const uint8_t command : on ? kOn : kOff) {
        bus.write(command);
    }
    return bus.endTransmission() == 0;
}

}  // namespace sdv::vehicle
