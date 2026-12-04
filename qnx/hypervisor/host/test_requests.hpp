/* What the host makes of the guest's request to run the fault injection (tests/shm_log.h; C++17, no operating system calls, so the laptop test uses it).
 * Development builds only. The guest is not trusted: only a request with a number it has not shown before and one of the three known words is passed on, at most
 * one a second, and what a region holds when the host first sees it is taken as old. */
#ifndef SDV_HOST_TEST_REQUESTS_HPP
#define SDV_HOST_TEST_REQUESTS_HPP
#include <cstdint>

namespace sdv::host {

class TestRequests {
public:
    /* The numbers of the requests passed on start after `from`, so that they differ from those of a program before. */
    explicit TestRequests(std::uint32_t from = 0U) noexcept : number_(from) {}

    /* Another region than before. */
    void newGuest() noexcept { fresh_ = true; }

    /* The guest's request word as it reads now; true if there is something to pass on, with the word for the safety core (qnx/safety_core/test_request.hpp).
     * `nowMs` is the host's monotonic clock. */
    bool take(std::uint32_t asked, std::uint64_t nowMs, std::uint32_t& word) noexcept;

private:
    std::uint32_t seen_ = 0U;
    std::uint32_t number_;           // of the requests passed on
    std::uint64_t passedMs_ = 0U;
    bool fresh_ = true;
};

}  // namespace sdv::host
#endif
