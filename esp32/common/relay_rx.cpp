#include "relay_rx.hpp"

namespace sdv::esp32 {

UsbFrameAssembler::Frame UsbFrameAssembler::feed(uint8_t uncheckedByte)
{
    Frame result;
    if (uncheckedByte != 0) {
        if (used_ < wire_.size()) {
            wire_[used_++] = uncheckedByte;
        } else {
            overflow_ = true;   // garbage without a delimiter cannot overflow the buffer; the frame is lost
        }
        return result;
    }
    if (used_ == 0 && !overflow_) {
        return result;   // repeated delimiters carry nothing
    }
    const bool tooLong = overflow_;
    const size_t size = used_;
    used_ = 0;
    overflow_ = false;
    if (tooLong) {
        ++droppedMalformed_;
        return result;
    }
    const size_t n = sdv::link::cobsDecode(wire_.data(), size, raw_.data(), raw_.size());
    if (n == 0) {
        ++droppedMalformed_;
        return result;
    }
    result.uncheckedRaw = raw_.data();
    result.uncheckedSize = n;
    return result;
}

}  // namespace sdv::esp32
