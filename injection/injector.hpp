/* The injector at the sending end (docs/architecture/fault_injection.md; C++17, no operating system, no heap). It does two things for the test that is in hand:
 * it says what the simulated vehicle and remote are to report, around the test and while it runs, and once the test is started it changes what is put on the
 * link: every frame goes through apply() just before it is sent. At most one test runs at a time. It is used by the fault injector board (esp32/fault_injector);
 * the vehicle firmware can use the same code later. It knows nothing about the radio, the console or the receiver. */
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

/* What the simulated vehicle and remote are to report instead of their made-up signals. */
struct Inputs {
    Demands demands{};
    Sensor sensor = Sensor::AsModelled;
    Motion motion = Motion::AsModelled;
    std::uint32_t elapsedMs = 0U;   // since the motion data began to change
    bool secondPulse = false;       // for what comes and goes: in its second half
};

class Injector {
public:
    static constexpr std::uint32_t kRestMs = 1000U;   // a test's situation begins with this long at full brake, so that the gear can be engaged

    /* Sets up the situation around a test: from now on inputs() gives it. False if there is no such test or one is running. */
    bool prepare(std::uint16_t testId, std::uint32_t nowMs) noexcept;

    /* Starts a test of the catalogue. False if there is no such test or one is running. `nowMs` is the sender's milliseconds since it started. */
    bool start(std::uint16_t testId, std::uint32_t nowMs) noexcept;

    /* Back to the made-up signals. */
    void release() noexcept;

    /* What is to be reported now; false if no test is in hand and the signals are free. */
    bool inputs(std::uint32_t nowMs, Inputs& out) const noexcept;

    /* The identifier of the running test, 0 if none. */
    std::uint16_t activeTest(std::uint32_t nowMs) const noexcept;

    /* How many frames the test started last has damaged, changed, delayed or held back. */
    std::uint32_t framesAffected() const noexcept { return affected_; }

    /* What to put on the link for a frame that is due: sets its test tag, encodes it and applies the running test. False if nothing is to be sent now. */
    bool apply(sdv::link::Frame frame, std::uint32_t nowMs, Packet& out) noexcept;

private:
    static constexpr std::size_t kUnits = 2U;       // the vehicle and the remote
    static constexpr std::size_t kHeldCount = 96U;   // more than the frames the remote sends in kDelayMs

    struct Held {
        Packet packet{};
        std::uint32_t dueMs = 0U;
    };

    const Test* running(std::uint32_t nowMs) const noexcept;
    bool delay(const Packet& packet, std::uint32_t nowMs, Packet& out) noexcept;

    const Test* prepared_ = nullptr;
    std::uint32_t preparedMs_ = 0U;
    const Test* test_ = nullptr;   // started last
    std::uint32_t startedMs_ = 0U;
    bool corruptedOne_ = false;
    std::uint32_t affected_ = 0U;
    std::array<Packet, kUnits> lastGood_{};   // per unit: the last frame sent unchanged, for Fault::Repeat
    std::array<Held, kHeldCount> held_{};     // a ring of the frames that wait, for Fault::Delay
    std::size_t heldFirst_ = 0U;
    std::size_t heldCount_ = 0U;
};

}  // namespace sdv::injection
#endif
