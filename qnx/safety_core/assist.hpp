/* The safety functions that work on top of the answer of control_logic.hpp (C++17, no operating system calls): emergency braking and the rear-steering stability
 * control, each fed from the shared region. They can add brake, take the throttle away and set the rear steering; they never add throttle or take brake away.
 * Unlike decide(), they remember the past, so there is one object and it is called once per command cycle. */
#ifndef SDV_CORE_ASSIST_HPP
#define SDV_CORE_ASSIST_HPP
#include <cstdint>

#include "control_logic.hpp"
#include "emergency_brake.hpp"
#include "stability.hpp"
#include "vehicle_state.hpp"

namespace sdv::core {

constexpr uint8_t kButtonRally = 0x04U;   // of the remote demands: tolerate a steady slide

/* What the safety functions did in a command they were applied to, as the shared region tells it. */
AssistReport reportOf(const DriveCommand& command) noexcept;

class Assist {
public:
    /* Changes the command decided for this cycle. `nowMs` is the host's monotonic clock. `rearRequestDeciDeg`: the rear angle of the rear-steering mode
     * (rear_steer.hpp), which the command carries unless the stability control overrides it. */
    void apply(const Region& region, uint64_t nowMs, int16_t rearRequestDeciDeg, DriveCommand& command) noexcept;
    /* The report for `command`, the one apply() was last called with, with what is not part of a command: the warning before emergency braking. */
    AssistReport report(const DriveCommand& command) const noexcept;
    /* Emergency braking off (true) for recordings, from the Logs application of a development build (test_request.hpp): it then does nothing and reports
     * itself unavailable; on again it starts afresh. */
    void setEmergencyOff(bool off) noexcept;

private:
    EmergencyBrake brake_{};
    Stability stability_{};
    bool aboutToBrake_ = false;
    bool throttleCut_ = false;   // emergency braking takes the throttle away
    bool emergencyOff_ = false;
};

}  // namespace sdv::core
#endif
