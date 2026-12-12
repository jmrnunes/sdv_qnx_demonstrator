/* The hazard lights the infotainment's button asks for, on their way to the safety core (C++17, no operating system calls). The program that copies the
 * vehicle's data to Linux (qnx/hypervisor/host/vehicle_view.cpp) checks what the guest wrote (hazard_proposals.hpp) and puts it into a small shared object of
 * the host; the safety core reads it (hazard_port.hpp) and lights the hazard lights while the screen or the remote asks for them (body_controls.hpp). Since
 * 2026-12-11; before, the button only showed its own state. The object holds one word:
 *   bits 31..16  the host's number of the request (1 and up, so that no request reads as 0)
 *   bits 15..0   1: on, 0: off */
#ifndef SDV_CORE_HAZARD_REQUEST_HPP
#define SDV_CORE_HAZARD_REQUEST_HPP
#include <atomic>
#include <cstdint>

namespace sdv::core {

constexpr const char* kHazardRequestName = "/sdv_hazard_request";

struct HazardRequestWord {
    std::atomic<std::uint32_t> word{0U};   // hazardWord(); 0: nothing asked yet
};

constexpr std::uint32_t hazardWord(std::uint32_t number, bool on) noexcept
{
    return ((number & 0xFFFFU) << 16U) | (on ? 1U : 0U);
}

/* Which words read from the object are new: what stands there when first seen is old, so that a core that starts again does not light the hazard lights from
 * a request made before it. */
class HazardRequests {
public:
    /* True with `on` for a new request. */
    bool take(std::uint32_t word, bool& on) noexcept
    {
        if (first_) {
            first_ = false;
            seen_ = word;
            return false;
        }
        if (word == seen_) {
            return false;
        }
        seen_ = word;
        if (((word >> 16U) == 0U) || ((word & 0xFFFFU) > 1U)) {
            return false;   // not one the host writes
        }
        on = (word & 0xFFFFU) == 1U;
        return true;
    }

private:
    bool first_ = true;
    std::uint32_t seen_ = 0U;
};

}  // namespace sdv::core
#endif
