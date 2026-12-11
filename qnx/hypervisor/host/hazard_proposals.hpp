/* What the host makes of the guest's hazard button (tests/shm_vehicle.h, `hazard_request`; C++17, no operating system calls, so the laptop test uses it). The
 * guest is not trusted: only a request that differs from the one before, with a number, and asks for on or off is passed on, with a number of the host's own, at
 * most five a second, and what a region holds when the host first sees it is taken as old. The safety core lights the hazard lights (hazard_request.hpp). */
#ifndef SDV_HOST_HAZARD_PROPOSALS_HPP
#define SDV_HOST_HAZARD_PROPOSALS_HPP
#include <cstdint>

namespace sdv::host {

class HazardRequestFilter {
public:
    /* The numbers of the words passed on start after `from`, so that they differ from those of a program before. */
    explicit HazardRequestFilter(std::uint32_t from = 0U) noexcept : number_(from) {}

    /* Another region than before. */
    void newGuest() noexcept { fresh_ = true; }

    /* The guest's word as it reads now; true if there is something to pass on, with the word for the safety core (qnx/safety_core/hazard_request.hpp). */
    bool take(std::uint32_t asked, std::uint64_t nowMs, std::uint32_t& word) noexcept;

private:
    std::uint32_t seen_ = 0U;
    std::uint32_t number_;
    std::uint64_t passedMs_ = 0U;
    bool fresh_ = true;
};

}  // namespace sdv::host
#endif
