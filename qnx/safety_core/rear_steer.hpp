/* The rear steering the infotainment asks for (docs/architecture/rear_steering.md; C++17, no operating system calls, no heap). The infotainment computes the
 * rear angle from the vehicle's data it is given; the core takes it as it takes the driver's steering from the remote. This part receives the requests
 * (rear_request.hpp, through rear_port.hpp) and measures the link: how many arrive, how many are missing, and how old the vehicle's motion sample an angle was
 * computed from is when the angle reaches the core, which is the round trip through Linux (risk R17).
 *
 * The angle is applied as asked, within the servo's range, while the newest request is recent: it arrived at most kRearRequestHoldMs ago and was computed from a
 * motion sample the core remembers that was at most kRearRequestMaxAgeMs old. Otherwise, and whenever the core's command is not normal (a safe state), the rear
 * returns to the centre at the stability control's return rate. The stability control overrides this angle while it corrects (stability.hpp). */
#ifndef SDV_CORE_REAR_STEER_HPP
#define SDV_CORE_REAR_STEER_HPP
#include <array>
#include <cstddef>
#include <cstdint>

#include "vehicle_state.hpp"

namespace sdv::core {

constexpr std::uint64_t kRearRequestMaxAgeMs = 100U;   // an angle computed from a motion sample older than this is late, and not applied; a guess
constexpr std::uint64_t kRearRequestHoldMs = 100U;     // the newest request is applied for this long after it arrived (about three requests); a guess

class RearSteer {
public:
    /* The newest motion sample the core holds: its sender counter and when it was published (the host's clock). Call every cycle; a repeated counter is ignored. */
    void noteMotion(std::uint32_t counter, std::uint64_t arrivedMs) noexcept;
    /* A word read from the request object at `nowMs` (rear_request.hpp). The first word seen is taken as old. Returns true if it was a new request. */
    bool take(std::uint64_t word, std::uint64_t nowMs) noexcept;
    /* The rear angle for this cycle's command, in 0.1 degree, positive left. `normal`: the core's command is in its normal mode, not a safe state. Call once
     * per command cycle, after take(). */
    std::int16_t step(std::uint64_t nowMs, bool normal) noexcept;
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
    bool usable_ = false;            // the newest request may be applied: its sample was known and not too old
    std::uint64_t takenAtMs_ = 0U;   // when it arrived
    std::int16_t wantedDeciDeg_ = 0;   // its angle, within the servo's range
    float appliedDeciDeg_ = 0.0F;
    bool stepped_ = false;
    std::uint64_t lastStepMs_ = 0U;
    RearSteerReport report_{};
};

}  // namespace sdv::core
#endif
