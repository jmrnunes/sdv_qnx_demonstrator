/* What the remote can tell about its connection from the frames it hears (free of the hardware, so that the laptop can test it).
 *
 * The radio is a broadcast: the remote hears the vehicle's frames (unit 1) and the safety core's (unit 3, relayed by the gateway) whoever they are for. It cannot tell
 * whether its own frames arrive, because a broadcast has no acknowledgement; "connected" here means "heard", which shows the vehicle and the core are on the air
 * and the remote's receiver works, not that they obey. The meaning of the colours is in docs/hardware/remote_pinout.md. */
#pragma once

#include <cstdint>

namespace sdv::remote {

enum class LinkState : uint8_t {
    None,     // the vehicle is not heard (red)
    Direct,   // the vehicle is heard, the safety core is not: only the vehicle can be reached (yellow)
    Full,     // both are heard (green)
};

class LinkWatch {
public:
    /* A frame counts for this long after it was heard; the vehicle and the core each send many times in that time. */
    static constexpr uint32_t kHeardMs = 500;

    void heardVehicle(uint32_t nowMs) noexcept
    {
        vehicleAtMs_ = nowMs;
        vehicleHeard_ = true;
    }

    void heardCore(uint32_t nowMs) noexcept
    {
        coreAtMs_ = nowMs;
        coreHeard_ = true;
    }

    bool vehicleHeard(uint32_t nowMs) const noexcept { return vehicleHeard_ && ((nowMs - vehicleAtMs_) < kHeardMs); }

    bool coreHeard(uint32_t nowMs) const noexcept { return coreHeard_ && ((nowMs - coreAtMs_) < kHeardMs); }

    LinkState state(uint32_t nowMs) const noexcept
    {
        if (!vehicleHeard(nowMs)) {
            return LinkState::None;
        }
        return coreHeard(nowMs) ? LinkState::Full : LinkState::Direct;
    }

private:
    uint32_t vehicleAtMs_ = 0;
    uint32_t coreAtMs_ = 0;
    bool vehicleHeard_ = false;
    bool coreHeard_ = false;
};

}  // namespace sdv::remote
