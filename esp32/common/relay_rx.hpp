/* The gateway's reading of the USB port, towards the radio (docs/architecture/link_frame.md; C++17, no operating system, no heap, so the firmware and the
 * laptop test use the same code). The gateway is a relay: it finds the frames in the byte stream and hands each one on, unchanged. It does not check
 * what is inside (the vehicle checks every frame it receives, as the safety core does for the other direction); all it needs is where a frame ends and
 * its COBS wrapping removed, which is what the radio carries.
 *
 * Feed it every byte from the port. When a zero delimiter ends a frame that unwraps, `feed` returns the frame's raw bytes; a frame that does not
 * unwrap, or that was too long, is counted and dropped, and the next delimiter starts a fresh one. */
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "frame.hpp"

namespace sdv::esp32 {

class UsbFrameAssembler {
public:
    struct Frame {
        const uint8_t* uncheckedRaw = nullptr;   // valid until the next call to feed
        size_t uncheckedSize = 0;
    };

    /* One byte from the port. Returns a frame with uncheckedSize > 0 when this byte completed one. */
    Frame feed(uint8_t uncheckedByte);

    uint32_t droppedMalformed() const { return droppedMalformed_; }   // too long, or COBS could not unwrap it

private:
    std::array<uint8_t, sdv::link::kMaxWireSize> wire_{};
    std::array<uint8_t, sdv::link::kMaxRawSize + 2> raw_{};
    size_t used_ = 0;
    bool overflow_ = false;
    uint32_t droppedMalformed_ = 0;
};

}  // namespace sdv::esp32
