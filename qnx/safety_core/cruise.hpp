/* Cruise control (docs/architecture/cruise_control.md; C++17, no operating system calls, no heap). The infotainment only proposes (cruise_request.hpp); whether
 * it is engaged, what it holds and when it ends is decided here.
 *
 *   engages   on a request, at the present speed, never at a remembered one: gear D, speed within the cruise range, brake released, vehicle and remote data
 *             current, emergency braking able to see and neither it nor the stability control acting
 *   ends      on the driver's brake, a gear change, emergency braking or its warning, the stability control acting, lost data, emergency braking unable to see,
 *             a speed that falls below the range or cannot be held, or a request
 *   throttle  holds the speed aimed at; the driver's larger demand goes before it
 *   speed     a proposal changes the set speed within the range and by a limited step; it is aimed at gradually
 *   lower     than set, by at most a few percent: behind an obstacle ahead that closes slowly, and over time uphill
 *   downhill  it only says that the vehicle would be recovering energy ("charging"); nothing recovers any */
#ifndef SDV_CORE_CRUISE_HPP
#define SDV_CORE_CRUISE_HPP
#include <array>
#include <cstddef>
#include <cstdint>

#include "control_logic.hpp"
#include "cruise_request.hpp"
#include "speed_filter.hpp"
#include "vehicle_state.hpp"

namespace sdv::core {

struct CruiseInput {
    std::uint64_t nowMs = 0U;
    bool dataCurrent = false;          // vehicle and remote are trusted
    float speedKmh = 0.0F;
    std::uint8_t gear = 'P';           // the vehicle's, and the one commanded
    std::uint8_t driverBrakePct = 0U;
    std::uint8_t driverThrottlePct = 0U;
    bool emergency = false;            // emergency braking brakes, or is about to
    bool blind = false;                // emergency braking cannot see the path
    bool stabilityActing = false;
    std::uint32_t distanceCounter = 0U;   // of the distance's sample, to tell a new one
    float aheadM = 1000.0F;               // the nearer front distance; large: nothing there
    bool pitchValid = false;
    float pitchDeg = 0.0F;                // nose up positive
};

class Cruise {
public:
    /* A proposal; it is judged at the next step. */
    void propose(CruiseAsk what, std::uint8_t kmh) noexcept;
    /* One control cycle. Returns the throttle cruise control asks for, 0 when it is not engaged. */
    std::uint8_t step(const CruiseInput& input) noexcept;
    const CruiseReport& report() const noexcept { return report_; }

private:
    static constexpr std::size_t kHistory = 16U;
    struct Sample {
        std::uint64_t atMs = 0U;
        float m = 0.0F;
    };

    CruiseEnd obstacle(const CruiseInput& input) const noexcept;   // why it may not be engaged now; None: it may
    void serve(const CruiseInput& input) noexcept;
    void engage(const CruiseInput& input) noexcept;
    void end(CruiseEnd why) noexcept;
    void refuse(CruiseEnd why) noexcept;
    void follow(const CruiseInput& input) noexcept;
    void slope(const CruiseInput& input, float seconds) noexcept;
    float closingMps(const CruiseInput& input, bool& known) noexcept;

    CruiseReport report_{};
    bool asked_ = false;
    CruiseAsk what_ = CruiseAsk::Off;
    std::uint8_t kmh_ = 0U;
    std::uint64_t lastMs_ = 0U;
    float aimKmh_ = 0.0F;          // the speed held now, on its way to what is wanted
    float integralPct_ = 0.0F;
    float throttlePct_ = 0.0F;
    std::uint64_t slowSinceMs_ = 0U;
    std::array<Sample, kHistory> history_{};
    std::size_t samples_ = 0U;
    std::uint32_t distanceCounter_ = 0U;
    std::uint64_t closingSinceMs_ = 0U;   // since the obstacle ahead has been closing fast enough; 0: it is not
    float followKmh_ = 0.0F;       // the speed of the vehicle followed; 0: none
    std::uint64_t followedMs_ = 0U;
    std::uint64_t upSinceMs_ = 0U;
    std::uint64_t downSinceMs_ = 0U;
    float climbPct_ = 0.0F;        // how much of the set speed the climb has taken
};

/* Cruise control fed from the core's region and applied to the command, after the safety functions (assist.hpp) have had theirs. It adds throttle only while
 * engaged, and only up to what the core's command may carry. */
class CruiseControl {
public:
    void propose(CruiseAsk what, std::uint8_t kmh) noexcept { cruise_.propose(what, kmh); }
    void apply(const Region& region, std::uint64_t nowMs, CommandMode mode, const AssistReport& assist, DriveCommand& command) noexcept;
    CruiseReport report() const noexcept
    {
        CruiseReport report = cruise_.report();
        report.speedIgnored = speed_.ignored();
        return report;
    }

private:
    Cruise cruise_{};
    SpeedFilter speed_{};   // cruise control acts on the checked and smoothed speed
};

/* Which words read from the request object are new: what stands there when first seen is old, so that a core that starts again does nothing by it. */
class CruiseProposals {
public:
    bool take(std::uint32_t word, CruiseAsk& what, std::uint8_t& kmh) noexcept;

private:
    bool first_ = true;
    std::uint32_t seen_ = 0U;
};

}  // namespace sdv::core
#endif
