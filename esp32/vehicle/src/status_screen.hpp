/* A few lines of text on the vehicle's small display (SH1106, 128 x 64, bus 0). The picture is sent to the display one strip at a time, since sending all of it
 * takes about 34 ms, longer than the vehicle's period on the radio. */
#pragma once

#include <Wire.h>

#include <array>
#include <cstdint>

namespace sdv::vehicle {

class StatusScreen {
public:
    static constexpr size_t kLines = 5;
    static constexpr size_t kLineChars = 22;
    using Lines = std::array<std::array<char, kLineChars>, kLines>;

    /* False if no display answers; the other calls then do nothing. */
    bool begin(TwoWire& bus);
    /* The text to show; takes effect from the next whole picture. */
    void set(const Lines& lines) { wanted_ = lines; }
    /* Sends the next strip. */
    void step();

private:
    Lines wanted_{};
    uint8_t strip_ = 0;
    bool present_ = false;
};

}  // namespace sdv::vehicle
