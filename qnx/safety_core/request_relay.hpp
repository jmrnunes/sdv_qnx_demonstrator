/* The safety core's passing on of a request to run the fault injection (test_request.hpp), in a development build only (-DSDV_FAULT_INJECTION; C++17, QNX): when
 * the word changes, a frame of its own (type 6, esp32/common/sim_signals.hpp) goes out several times beside the commands. What stands in the word when the core
 * first sees it is taken as old, so that a core that starts again starts nothing. The two words that switch emergency braking off and on are kept here and not
 * sent (EmergencySwitch). A production build contains none of this. */
#ifndef SDV_CORE_REQUEST_RELAY_HPP
#define SDV_CORE_REQUEST_RELAY_HPP
#include <cstddef>
#include <cstdint>

#include "test_request.hpp"

namespace sdv::core {

class RequestRelay {
public:
    static constexpr std::uint64_t kRetryMs = 500U;    // looks for the object this often until it is there
    static constexpr std::uint8_t kSends = 6U;         // each request goes out this often ...
    static constexpr std::uint64_t kBetweenMs = 60U;   // ... this far apart

    /* The frame to write now, if one is due: encoded for the wire into `out` with the counter given; 0 if none. */
    std::size_t due(std::uint64_t nowMs, std::uint32_t counter, std::uint32_t timestampMs, std::uint8_t* out, std::size_t capacity) noexcept;
    /* Emergency braking switched off from the Logs application. */
    bool emergencyOff() const noexcept { return emergency_.off(); }

private:
    const TestRequestWord* request_ = nullptr;
    std::uint64_t nextAttemptMs_ = 0U;
    std::uint64_t nextSendMs_ = 0U;
    std::uint32_t seen_ = 0U;
    std::uint8_t left_ = 0U;
    EmergencySwitch emergency_{};
};

}  // namespace sdv::core
#endif
