/* The safety core's reading of the infotainment's proposals about cruise control (cruise_request.hpp; C++17, QNX): the host's shared object, mapped read-only. */
#ifndef SDV_CORE_CRUISE_PORT_HPP
#define SDV_CORE_CRUISE_PORT_HPP
#include <cstdint>

#include "cruise.hpp"

namespace sdv::core {

class CruisePort {
public:
    static constexpr std::uint64_t kRetryMs = 500U;   // looks for the object this often until it is there

    /* Hands a new proposal, if there is one, to `cruise`. */
    void poll(std::uint64_t nowMs, CruiseControl& cruise) noexcept;

private:
    const CruiseRequestWord* request_ = nullptr;
    std::uint64_t nextAttemptMs_ = 0U;
    CruiseProposals proposals_{};
};

}  // namespace sdv::core
#endif
