/* The speed the core publishes for the cluster's speedometer (Region::speed): the vehicle's reading averaged over two turns of the speed sensor (speed_filter.hpp),
 * with the same rule for a current reading as cruise control (cruise.cpp, CruiseControl::apply), so that the driver sees the speed it holds. C++17, no operating
 * system calls, no heap. */
#ifndef SDV_CORE_SPEED_SHOWN_HPP
#define SDV_CORE_SPEED_SHOWN_HPP
#include <cstdint>

#include "control_logic.hpp"
#include "speed_filter.hpp"
#include "vehicle_state.hpp"

namespace sdv::core {

class SpeedShown {
public:
    /* The report from the region's vehicle slot at `nowMs`; windowMs 0 when there is no current reading (the cluster then shows the reading as it is). */
    SpeedReport report(const Region& region, std::uint64_t nowMs) noexcept
    {
        VehicleState vehicle;
        std::uint64_t vehicleAtMs = 0U;
        const bool current = readConsistent(region.vehicle, vehicle, vehicleAtMs) && ((vehicle.flags & 0x01U) != 0U) && ((nowMs - vehicleAtMs) <= kStaleAfterMs);
        const float mps = speed_.step(current, static_cast<float>(vehicle.speedMmPerS) / 1000.0F, vehicle.timestampMs);
        SpeedReport report;
        report.speedMmPerS = static_cast<std::uint32_t>((mps * 1000.0F) + 0.5F);
        report.windowMs = current ? static_cast<std::uint16_t>(speed_.windowMs()) : static_cast<std::uint16_t>(0U);
        return report;
    }

private:
    SpeedFilter speed_{};
};

}  // namespace sdv::core
#endif
