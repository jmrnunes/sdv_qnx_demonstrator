/* What the host makes of the guest's rear-steering requests (tests/shm_vehicle.h; C++17, no operating system calls, so the laptop test uses it). The guest is
 * not trusted: only a request that differs from the one before (each names the motion sample it was computed from) and whose angle is within the rear's range is passed on, with a number
 * of the host's own, at most one every kApartMs; what a region holds when the host first sees it is taken as old. The safety core takes the angle as it takes
 * the driver's steering (qnx/safety_core/rear_steer.hpp). */
#ifndef SDV_HOST_REAR_PROPOSALS_HPP
#define SDV_HOST_REAR_PROPOSALS_HPP
#include <cstdint>

namespace sdv::host {

class RearRequestFilter {
public:
    static constexpr std::uint64_t kApartMs = 20U;   // at most 50 a second: more than the guest's 30 updates a second, so none is held back in normal use

    /* The numbers of the words passed on start after `from`, so that they differ from those of a program before. */
    explicit RearRequestFilter(std::uint32_t from = 0U) noexcept : number_(from) {}

    /* Another region than before. */
    void newGuest() noexcept { fresh_ = true; }

    /* The guest's request as it reads now; true if there is something to pass on, with the word for the safety core (qnx/safety_core/rear_request.hpp). */
    bool take(std::uint32_t asked, std::uint64_t nowMs, std::uint64_t& word) noexcept;

    /* Requests refused for an angle out of range. */
    std::uint32_t refused() const noexcept { return refused_; }

private:
    std::uint32_t seen_ = 0U;
    std::uint32_t number_;
    std::uint64_t passedMs_ = 0U;
    std::uint32_t refused_ = 0U;
    bool fresh_ = true;
};

}  // namespace sdv::host
#endif
