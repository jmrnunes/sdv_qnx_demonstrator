/* The receiving side of the safety core, version 1 (qnx/safety_core/README.md; C++17, no operating system calls).
 * Bytes in, accepted state out: every byte goes through the link decoder, every decoded frame through the FrameChecker, and an accepted frame is
 * published into the Region as the single writer. Every refusal is counted by reason. It does not yet send anything to the gateway (no heartbeat),
 * does not apply the safety functions (braking, steering, limp-mode request) and does not check the values against ranges: the signal tables of
 * vehicle_api.md are not written. */
#ifndef SDV_CORE_SAFETY_CORE_HPP
#define SDV_CORE_SAFETY_CORE_HPP

#include <cstdint>

#include "frame.hpp"
#include "frame_checker.hpp"
#include "vehicle_state.hpp"

namespace sdv::core {

class SafetyCore {
public:
    /* The region must outlive the core and must already have been passed to initialise(). The core is its only writer. */
    explicit SafetyCore(Region& region) noexcept : region_(region) {}

    /* One byte of the stream, as it came from the cable and unchecked. `nowMs` is the host's monotonic clock when the read that delivered it returned. */
    void feed(uint8_t uncheckedByte, uint64_t nowMs) noexcept;

private:
    void count(Reject reason) noexcept;
    void publishFrame(const sdv::link::Frame& frame, uint64_t nowMs) noexcept;

    Region& region_;
    sdv::link::StreamDecoder decoder_{};
    FrameChecker checker_{};
};

}  // namespace sdv::core
#endif
