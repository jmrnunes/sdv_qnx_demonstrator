/* What the partition guardian tells its subscribers through QNX message passing, as it acts (C++17, no operating system calls; README.md). The guardian
 * attaches the name kNoticeName; a subscriber (the auditor) opens it, registers a pulse event and sends kSubscribe with it; the guardian then delivers that
 * event, with the notice packed in its value, each time it restarts or switches off the guest. Delivering never blocks the guardian, so a subscriber that
 * hangs cannot hold it up. The shared region (guardian_state.hpp) stays as it is: this is a second, immediate way to the same facts. */
#ifndef SDV_GUARDIAN_NOTICE_HPP
#define SDV_GUARDIAN_NOTICE_HPP
#include <cstdint>

namespace sdv::guardian {

constexpr const char* kNoticeName = "sdv_guardian";   // under /dev/name/local on QNX
constexpr uint16_t kSubscribeType = 0x0200U;          // the message's type, above the operating system's own (_IO_MAX)
constexpr int kNoticePulseCode = 1;                    // the pulse code a subscriber registers (_PULSE_CODE_MINAVAIL)

struct Notice {
    uint32_t restarts = 0U;   // restarts the guardian has made since it started (the last 16 bits)
    uint32_t reason = 0U;     // a Reason of guardian_logic.hpp
    bool off = false;         // the guest is switched off until the host is restarted
};

/* The notice in the 32-bit value of a pulse: restarts in bits 0 to 15, the reason in 16 to 23, off in bit 24. */
constexpr int32_t packNotice(const Notice& notice) noexcept
{
    const uint32_t word = (notice.restarts & 0xFFFFU) | ((notice.reason & 0xFFU) << 16U) | (notice.off ? (1U << 24U) : 0U);
    return static_cast<int32_t>(word);
}

constexpr Notice unpackNotice(int32_t value) noexcept
{
    const uint32_t word = static_cast<uint32_t>(value);
    Notice notice;
    notice.restarts = word & 0xFFFFU;
    notice.reason = (word >> 16U) & 0xFFU;
    notice.off = ((word >> 24U) & 1U) != 0U;
    return notice;
}

}  // namespace sdv::guardian
#endif
