/* A request to run the fault injection, on its way from the infotainment's Logs application to the vehicle set (C++17; development builds only). The program that
 * copies the record to Linux (qnx/hypervisor/host/log_view.cpp) checks what the guest asked and writes it into a small shared object of the host; the safety core
 * (request_relay.hpp) passes it on to the vehicle through the gateway. Two words are for the core itself and go no further: emergency braking off and on
 * again, for recordings (2026-12-13, the author); off holds until asked on or the core starts again. Nothing else in the core depends on the word. The object
 * holds one word. */
#ifndef SDV_CORE_TEST_REQUEST_HPP
#define SDV_CORE_TEST_REQUEST_HPP
#include <atomic>
#include <cstdint>

namespace sdv::core {

constexpr const char* kTestRequestName = "/sdv_test_request";

struct TestRequestWord {
    std::atomic<std::uint32_t> word{0U};   // the request's number in the upper 24 bits, what is asked in the lowest 8; 0: none yet
};

constexpr std::uint8_t kAskEmergencyOff = 3U;   // as SHM_LOG_ASK_AEB_OFF
constexpr std::uint8_t kAskEmergencyOn = 4U;    // as SHM_LOG_ASK_AEB_ON

constexpr std::uint32_t requestWord(std::uint32_t number, std::uint8_t what) noexcept { return (number << 8U) | what; }

/* The core's own two words (no operating system calls, so the laptop test uses it): emergency braking off, and on again. On at the start. */
class EmergencySwitch {
public:
    /* A new word; true if it was one of the two, which then go no further. */
    bool take(std::uint32_t word) noexcept
    {
        const std::uint32_t what = word & 0xFFU;
        if ((what != kAskEmergencyOff) && (what != kAskEmergencyOn)) {
            return false;
        }
        off_ = what == kAskEmergencyOff;
        return true;
    }
    bool off() const noexcept { return off_; }

private:
    bool off_ = false;
};

}  // namespace sdv::core
#endif
