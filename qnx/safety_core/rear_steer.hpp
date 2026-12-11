/* The rear steering the infotainment asks for (docs/architecture/rear_steering.md; C++17, no operating system calls, no heap). The infotainment computes the
 * rear angle from the vehicle's data it is given; the core takes it as it takes the driver's steering from the remote. This part receives the requests
 * (rear_request.hpp, through rear_port.hpp) and measures the link: how many arrive, how many are missing, and how old the vehicle's motion sample an angle was
 * computed from is when the angle reaches the core, which is the round trip through Linux (risk R17).
 *
 * Step 1 of the work (branch rear_steering): the link and its latency only; the angle is received and reported, not yet applied. */
#ifndef SDV_CORE_REAR_STEER_HPP
#define SDV_CORE_REAR_STEER_HPP
#include <array>
#include <cstddef>
#include <cstdint>

#include "vehicle_state.hpp"

namespace sdv::core {

constexpr std::uint64_t kRearRequestMaxAgeMs = 100U;   // an angle computed from a motion sample older than this is late; a guess

class RearSteer {
public:
    /* The newest motion sample the core holds: its sender counter and when it was published (the host's clock). Call every cycle; a repeated counter is ignored. */
    void noteMotion(std::uint32_t counter, std::uint64_t arrivedMs) noexcept;
    /* A word read from the request object at `nowMs` (rear_request.hpp). The first word seen is taken as old. Returns true if it was a new request. */
    bool take(std::uint64_t word, std::uint64_t nowMs) noexcept;
    const RearSteerReport& report() const noexcept { return report_; }

private:
    static constexpr std::size_t kMotionHistory = 64U;   // about two seconds of motion samples
    struct Arrival {
        std::uint32_t counter = 0U;
        std::uint64_t atMs = 0U;
    };
    bool arrival(std::uint32_t counter, std::uint64_t& atMs) const noexcept;   // `counter`: its lower 16 bits

    std::array<Arrival, kMotionHistory> arrivals_{};
    std::size_t next_ = 0U;
    bool haveMotion_ = false;
    std::uint32_t lastMotion_ = 0U;
    bool seenWord_ = false;
    std::uint64_t word_ = 0U;
    RearSteerReport report_{};
};

}  // namespace sdv::core
#endif
