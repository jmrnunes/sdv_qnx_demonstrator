/* A few lines of text on the vehicle's small display (SH1106, 128 x 64, bus 0). Each step does one small piece of work, so the caller's loop is never held long:
 * the first step of a picture draws the text in memory (about 3 ms), each of the next kPieces sends a quarter of one 8-pixel strip (32 bytes, about 1.3 ms).
 * A whole picture takes kPieces + 1 steps. Sending a whole strip per step took 5 ms and held the vehicle's loop up to 12 to 29 ms (S17, step D5). */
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
    /* Does the next piece of work: draw, or send one piece. */
    void step();

    static constexpr uint8_t kStrips = 8;            // of 8 pixel rows each
    static constexpr uint8_t kPiecesPerStrip = 4;    // of 4 tiles (32 pixels) across
    static constexpr uint8_t kPieces = kStrips * kPiecesPerStrip;

private:
    Lines wanted_{};
    uint8_t step_ = 0;   // 0: draw; 1 to kPieces: send piece step_ - 1
    bool present_ = false;
};

}  // namespace sdv::vehicle
