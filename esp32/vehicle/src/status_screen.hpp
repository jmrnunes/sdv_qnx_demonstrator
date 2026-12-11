/* A few lines of text on the vehicle's small display (SH1106, 128 x 64, bus 0). Each step does one small piece of work: the first step of a picture draws the
 * text in memory (about 3 ms), each of the next kPieces sends a quarter of one 8-pixel strip (32 bytes, about 1.3 ms). A whole picture takes kPieces + 1 steps.
 *
 * Two ways to run it:
 *   - step() from the caller's loop (the bench build);
 *   - startTask(): a task of its own at the lowest priority draws and sends a picture each time set() gives new text, so the vehicle's loop never runs the
 *     display. Called from the loop, each step held the vehicle's loop up to 27 to 30 ms once a second, cause not found (S17, step D5).
 * The bus is shared with the loop's devices: the Wire library locks it for each transfer, so a transfer of the loop waits for at most one piece. */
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
    /* The text to show; takes effect from the next whole picture. Safe to call from another task than the display's. */
    void set(const Lines& lines);
    /* Does the next piece of work: draw, or send one piece. Not with startTask. */
    void step();
    /* After begin: the display's own task, which shows each new text set() gives. False if it could not start (or no display). */
    bool startTask();

    static constexpr uint8_t kStrips = 8;            // of 8 pixel rows each
    static constexpr uint8_t kPiecesPerStrip = 4;    // of 4 tiles (32 pixels) across
    static constexpr uint8_t kPieces = kStrips * kPiecesPerStrip;

private:
    static void run(void* self);
    Lines wanted_{};   // guarded by a spinlock in the .cpp: set() and the drawing may be on different tasks
    void* task_ = nullptr;   // the display's task once started (a FreeRTOS TaskHandle_t)
    uint8_t step_ = 0;   // 0: draw; 1 to kPieces: send piece step_ - 1
    bool present_ = false;
};

}  // namespace sdv::vehicle
