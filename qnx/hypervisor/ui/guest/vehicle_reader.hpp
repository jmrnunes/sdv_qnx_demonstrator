/* The vehicle's motion, speed and cruise control as the host gives them to this guest (tests/shm_vehicle.h; C++17, no operating system calls, so the laptop test uses it too), turned into
 * what the attitude screen shows. */
#ifndef SDV_GUEST_VEHICLE_READER_HPP
#define SDV_GUEST_VEHICLE_READER_HPP
#include <cstdint>

#include "../../tests/shm_vehicle.h"
#include "attitude.hpp"
#include "cruise_app.hpp"

namespace sdv::ui {

/* What the host gives for the rear steering (tests/shm_vehicle.h). */
struct RearData {
    bool current{false};             // the front angle and its sample's counter are current
    unsigned gear{0U};               // 'P' 'R' 'N' 'D'; 0: not known
    int frontDeciDeg{0};             // the front angle the vehicle reports, 0.1 degree, positive left
    std::uint32_t motionCounter{0U};
    bool applying{false};            // the safety core's report
    int appliedDeciDeg{0};
    unsigned ageMs{0U};              // the round trip the core measured last
};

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
    std::uint32_t beat_{0U};
    double beatAt_{0.0};
    bool heard_{false};
};

}  // namespace sdv::ui
#endif
