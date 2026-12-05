/* What the infotainment proposes about cruise control, on its way to the safety core (C++17). The program that copies the vehicle's data to Linux
 * (qnx/hypervisor/host/vehicle_view.cpp) checks what the guest asked and writes it into a small shared object of the host; the safety core reads it, and alone
 * decides what is done (cruise.hpp). The object holds one word. */
#ifndef SDV_CORE_CRUISE_REQUEST_HPP
#define SDV_CORE_CRUISE_REQUEST_HPP
#include <atomic>
#include <cstdint>

namespace sdv::core {

constexpr const char* kCruiseRequestName = "/sdv_cruise_request";

enum class CruiseAsk : std::uint8_t {
    Off = 0U,
    On = 1U,      // hold the present speed
    Speed = 2U,   // while on: the speed given is proposed as the set speed
};

struct CruiseRequestWord {
    std::atomic<std::uint32_t> word{0U};   // cruiseWord(); 0: nothing asked yet
};

/* The request's number (1 and up, so that no request reads as 0) in the upper 16 bits, what is asked in the next 8, the speed in km/h in the lowest 8. */
constexpr std::uint32_t cruiseWord(std::uint32_t number, CruiseAsk what, std::uint8_t kmh) noexcept
{
    return ((number & 0xFFFFU) << 16U) | (static_cast<std::uint32_t>(what) << 8U) | kmh;
}

}  // namespace sdv::core
#endif
