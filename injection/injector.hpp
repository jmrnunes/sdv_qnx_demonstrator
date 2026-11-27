/* The injector at the sending end (docs/architecture/fault_injection.md; C++17, no operating system, no heap): once a test is started, it changes what is put
 * on the link while the test runs: every frame goes through apply() just before it is sent. At most one test runs at a time. It is used by the fault injector
 * board (esp32/fault_injector); the vehicle firmware can use the same code later. It acts on the frames only: it knows nothing about the radio, the console or the receiver. */
#ifndef SDV_INJECTION_INJECTOR_HPP
#define SDV_INJECTION_INJECTOR_HPP
#include <array>
#include <cstddef>
#include <cstdint>

#include "catalogue.hpp"
#include "frame.hpp"

namespace sdv::injection {

/* A raw frame ready for the link. */
struct Packet {
    std::array<std::uint8_t, sdv::link::kMaxRawSize> bytes{};
    std::size_t size = 0U;
};

class Injector {
public:
    /* Starts a test of the catalogue. False if there is no such test or one is running. `nowMs` is the sender's milliseconds since it started. */
    bool start(std::uint16_t testId, std::uint32_t nowMs) noexcept;

    /* The identifier of the running test, 0 if none. */
    std::uint16_t activeTest(std::uint32_t nowMs) const noexcept;

    /* How many frames the test started last has damaged, replaced or held back. */
    std::uint32_t framesAffected() const noexcept { return affected_; }

    /* What to put on the link for a frame that is due: sets its test tag, encodes it and applies the running test. False if nothing is to be sent. */
    bool apply(sdv::link::Frame frame, std::uint32_t nowMs, Packet& out) noexcept;

private:
    static constexpr std::size_t kTargets = 2U;   // the vehicle and the remote

    const Test* running(std::uint32_t nowMs) const noexcept;

    const Test* test_ = nullptr;
    std::uint32_t startedMs_ = 0U;
    bool corruptedOne_ = false;
    std::uint32_t affected_ = 0U;
    std::array<Packet, kTargets> lastGood_{};   // per target: the last frame sent unchanged, for Fault::Repeat
};

}  // namespace sdv::injection
#endif
