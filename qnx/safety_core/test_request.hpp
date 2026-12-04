/* A request to run the fault injection, on its way from the infotainment's Logs application to the vehicle set (C++17; development builds only). The program that
 * copies the record to Linux (qnx/hypervisor/host/log_view.cpp) checks what the guest asked and writes it into a small shared object of the host; the safety core
 * (request_relay.hpp) passes it on to the vehicle through the gateway. The core decides nothing by it. The object holds one word. */
#ifndef SDV_CORE_TEST_REQUEST_HPP
#define SDV_CORE_TEST_REQUEST_HPP
#include <atomic>
#include <cstdint>

namespace sdv::core {

constexpr const char* kTestRequestName = "/sdv_test_request";

struct TestRequestWord {
    std::atomic<std::uint32_t> word{0U};   // the request's number in the upper 24 bits, what is asked in the lowest 8; 0: none yet
};

constexpr std::uint32_t requestWord(std::uint32_t number, std::uint8_t what) noexcept { return (number << 8U) | what; }

}  // namespace sdv::core
#endif
