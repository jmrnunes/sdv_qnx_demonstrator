/* The vehicle state region as text, one line per slot (C++17, no operating system calls). Shared by state_dump, which prints it once a second, and by the
 * status resource manager (qnx/status_resmgr), which serves it as /dev/sdv/vehicle. A reader only: it never writes the region. */
#ifndef SDV_CORE_STATE_TEXT_HPP
#define SDV_CORE_STATE_TEXT_HPP
#include <cstddef>
#include <cstdint>

#include "vehicle_state.hpp"

namespace sdv::core {

constexpr std::size_t kStateTextSize = 4096U;   // enough for every line at its longest

/* Writes the region as it is at `nowMs` into `out` (at most `size` bytes, always ended with a 0) and returns the length written; a text cut short ends at size - 1. */
std::size_t formatState(const Region& region, uint64_t nowMs, char* out, std::size_t size) noexcept;

}  // namespace sdv::core
#endif
