/* The safety core's reading of the infotainment's hazard-light requests (hazard_request.hpp; C++17, QNX): the host's shared object, mapped read-only. */
#ifndef SDV_CORE_HAZARD_PORT_HPP
#define SDV_CORE_HAZARD_PORT_HPP
#include <cstdint>

#include "body_controls.hpp"
#include "hazard_request.hpp"

namespace sdv::core {

class HazardPort {
public:
    static constexpr std::uint64_t kRetryMs = 500U;   // looks for the object this often until it is there

    /* Hands a new request, if there is one, to `body`. */
    void poll(std::uint64_t nowMs, BodyControls& body) noexcept;

private:
    const HazardRequestWord* request_ = nullptr;
    std::uint64_t nextAttemptMs_ = 0U;
    HazardRequests requests_{};
};

}  // namespace sdv::core
#endif
