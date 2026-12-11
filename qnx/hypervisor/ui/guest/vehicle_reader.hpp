/* The vehicle's motion, speed, cruise control, rear steering and commanded lights as the host gives them to this guest (tests/shm_vehicle.h; C++17, no operating system calls, so the laptop test uses it too), turned into
 * what the attitude screen shows. */
#ifndef SDV_GUEST_VEHICLE_READER_HPP
#define SDV_GUEST_VEHICLE_READER_HPP
#include <cstdint>

#include "../../tests/shm_vehicle.h"
#include "attitude.hpp"
#include "cruise_app.hpp"
#include "rear_app.hpp"

namespace sdv::ui {

class VehicleReader {
public:
    static constexpr double kSilentS = 1.0;   // a host that has not written for this long gives nothing current

    /* The region must outlive the reader; it is marked as ready for the host. */
    explicit VehicleReader(shm_vehicle& region) noexcept;

    /* The state at `now` (seconds, any steady clock). */
    AttitudeData read(double now) noexcept;
    /* Speed and cruise control as of the last read(). */
    const CruiseData& cruise() const noexcept { return cruiseNow_; }
    /* What the rear steering needs, as of the last read(). */
    const RearData& rear() const noexcept { return rearNow_; }
    /* The lights the core commands, as of the last read(): known (current), and whether they include the hazard lights. */
    bool lightsKnown() const noexcept { return lightsNow_; }
    bool hazardLit() const noexcept { return lightsNow_ && ((lightsBits_ & kHazardLight) != 0U); }
    /* Hands the hazard button's request to the host (Infotainment::takeHazardRequest). */
    void askHazard(std::uint32_t word) noexcept { region_.hazard_request = word; }
    /* Hands a proposal about cruise control to the host. */
    void propose(std::uint32_t word) noexcept { region_.cruise_request = word; }
    /* Hands the host the rear angle (0.1 degree, positive left) computed from the motion sample numbered `motionCounter`: one word (shm_vehicle.h). */
    void askRear(std::int16_t angleDeciDeg, std::uint32_t motionCounter) noexcept
    {
        region_.rear_request = ((motionCounter & 0xFFFFU) << 16U) | static_cast<std::uint16_t>(angleDeciDeg);
    }

private:
    shm_vehicle& region_;
    AttitudeData last_{};
    CruiseData cruise_{};
    CruiseData cruiseNow_{};
    RearData rear_{};
    RearData rearNow_{};
    static constexpr std::uint32_t kHazardLight = 0x20U;   // LightsReport (qnx/safety_core/vehicle_state.hpp)
    std::uint32_t lightsBits_{0U};
    bool lights_{false};      // as of the last whole update
    bool lightsNow_{false};   // and the host still writing
    std::uint32_t beat_{0U};
    double beatAt_{0.0};
    bool heard_{false};
};

}  // namespace sdv::ui
#endif
