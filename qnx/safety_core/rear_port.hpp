/* The safety core's reading of the infotainment's rear-steering requests (rear_request.hpp; C++17, QNX): the host's shared object, mapped read-only. */
#ifndef SDV_CORE_REAR_PORT_HPP
#define SDV_CORE_REAR_PORT_HPP
#include <cstdint>

#include "rear_request.hpp"
#include "rear_steer.hpp"

namespace sdv::core {

class RearPort {
public:
    static constexpr std::uint64_t kRetryMs = 500U;   // looks for the object this often until it is there

    /* Hands the word in the object, if the object is there, to `rear`. */
    void poll(std::uint64_t nowMs, RearSteer& rear) noexcept;

private:
    const RearRequestWord* request_ = nullptr;
    std::uint64_t nextAttemptMs_ = 0U;
};

}  // namespace sdv::core
#endif
