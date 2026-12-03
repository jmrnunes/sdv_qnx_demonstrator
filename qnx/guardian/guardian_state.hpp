/* What the partition guardian tells other programs on the host: one small shared region, /sdv_guardian, that it alone writes (C++17, no operating system
 * calls). The cluster shows the driver when the infotainment has been switched off; the auditor records every restart. */
#ifndef SDV_GUARDIAN_STATE_HPP
#define SDV_GUARDIAN_STATE_HPP
#include <atomic>
#include <cstdint>

namespace sdv::guardian {

constexpr const char* kStateName = "/sdv_guardian";   // under /dev/shmem on QNX
constexpr uint32_t kStateMagic = 0x44475653U;          // "SVGD" in little-endian bytes

struct State {
    std::atomic<uint32_t> magic{0U};        // written when the region is ready
    std::atomic<uint32_t> restarts{0U};     // restarts of the guest the guardian has made since it started
    std::atomic<uint32_t> lastReason{0U};   // of the last action: a Reason of guardian_logic.hpp
    std::atomic<uint32_t> off{0U};          // 1: the guest has been switched off until the host is restarted
};

}  // namespace sdv::guardian
#endif
