/* The rear-steering angle the infotainment asks for, on its way to the safety core (C++17; docs/architecture/rear_steering.md). The program that copies the
 * vehicle's data to Linux (qnx/hypervisor/host/vehicle_view.cpp) checks what the guest wrote and puts it into a small shared object of the host; the safety core
 * reads it (rear_port.hpp). The object holds one 64-bit word, so that the angle and what it was computed from are always read together:
 *   bits 63..48  the host's number of the request (1 and up, so that no request reads as 0)
 *   bits 47..32  the rear angle in 0.1 degree, positive to the left (as in the drive command)
 *   bits 31..16  unused (0)
 *   bits 15..0   the lower 16 bits of the counter of the vehicle's motion frame the angle was computed from: the core measures the round trip through Linux with
 *                it (it remembers the last two seconds of samples, far fewer than 65536) */
#ifndef SDV_CORE_REAR_REQUEST_HPP
#define SDV_CORE_REAR_REQUEST_HPP
#include <atomic>
#include <cstdint>

#include "calibration_values.hpp"

namespace sdv::core {

constexpr const char* kRearRequestName = "/sdv_rear_request";

/* The largest rear angle that may be asked for: the front wheels' largest angle (the steering wheel table's end), as the rear has the front's linkage. */
constexpr std::int16_t kRearRequestMaxDeciDeg = static_cast<std::int16_t>(sdv::calibration::kSteeringWheelTable[0].angleDeg * 10.0F);

static_assert(std::atomic<std::uint64_t>::is_always_lock_free, "the request word is shared between processes: it must be lock-free");

struct RearRequestWord {
    std::atomic<std::uint64_t> word{0U};   // rearWord(); 0: nothing asked yet
};

constexpr std::uint64_t rearWord(std::uint32_t number, std::int16_t angleDeciDeg, std::uint32_t source) noexcept
{
    return (static_cast<std::uint64_t>(number & 0xFFFFU) << 48U) | (static_cast<std::uint64_t>(static_cast<std::uint16_t>(angleDeciDeg)) << 32U) | (source & 0xFFFFU);
}
constexpr std::uint32_t rearNumber(std::uint64_t word) noexcept { return static_cast<std::uint32_t>(word >> 48U); }
constexpr std::int16_t rearAngle(std::uint64_t word) noexcept { return static_cast<std::int16_t>(static_cast<std::uint16_t>((word >> 32U) & 0xFFFFU)); }
constexpr std::uint32_t rearSource(std::uint64_t word) noexcept { return static_cast<std::uint32_t>(word & 0xFFFFU); }

}  // namespace sdv::core
#endif
