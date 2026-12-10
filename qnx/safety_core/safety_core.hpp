/* The receiving side of the safety core, version 1 (qnx/safety_core/README.md; C++17, no operating system calls).
 * Bytes in, accepted state out: every byte goes through the link decoder, every decoded frame through the FrameChecker, and an accepted frame is
 * written into the core's own copy of the state, from which it decides, and published into the shared Region as its single writer. Every refusal is
 * counted by reason, in the shared Region. It does not yet send anything to the gateway (no heartbeat),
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
    /* `own` is what the core decides from (control_logic.hpp, assist.hpp): memory that no other program can write. `shared` is what other programs read.
     * Both must outlive the core, and `shared` must already have been passed to initialise(). */
    SafetyCore(Region& own, Region& shared) noexcept : own_(own), shared_(shared) {}

    /* One region for both, for tests of the receiving side alone. */
    explicit SafetyCore(Region& region) noexcept : SafetyCore(region, region) {}

    /* One byte of the stream, as it came from the cable and unchecked. `nowMs` is the host's monotonic clock when the read that delivered it returned. */
    void feed(uint8_t uncheckedByte, uint64_t nowMs) noexcept;

private:
    void count(Reject reason) noexcept;
    void publishFrame(const sdv::link::Frame& frame, uint64_t nowMs) noexcept;
    void publishVehicle(const sdv::link::Frame& frame, uint64_t nowMs) noexcept;

    /* Writes a state into the core's own copy and into the shared region. */
    template <typename T>
    void put(Slot<T> Region::* slot, const T& value, uint64_t nowMs) noexcept
    {
        publish(own_.*slot, value, nowMs);
        if (&own_ != &shared_) {
            publish(shared_.*slot, value, nowMs);
        }
    }

    Region& own_;
    Region& shared_;
    sdv::link::StreamDecoder decoder_{};
    FrameChecker checker_{};
};

}  // namespace sdv::core
#endif
