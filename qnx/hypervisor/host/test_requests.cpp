/* See test_requests.hpp. */
#include "test_requests.hpp"

#include "../../safety_core/test_request.hpp"
#include "../tests/shm_log.h"

namespace sdv::host {

namespace {

constexpr std::uint64_t kApartMs = 1000U;
static_assert((sdv::core::kAskEmergencyOff == SHM_LOG_ASK_AEB_OFF) && (sdv::core::kAskEmergencyOn == SHM_LOG_ASK_AEB_ON), "the guest's and the core's words agree");

}  // namespace

bool TestRequests::take(std::uint32_t asked, std::uint64_t nowMs, std::uint32_t& word) noexcept
{
    if (fresh_) {
        fresh_ = false;
        seen_ = asked;
        return false;
    }
    if ((asked == seen_) || ((passedMs_ != 0U) && ((nowMs - passedMs_) < kApartMs))) {
        return false;   // nothing new, or too soon: looked at again later
    }
    seen_ = asked;
    const std::uint32_t what = asked & 0xFFU;
    if (what > SHM_LOG_ASK_AEB_ON) {
        return false;
    }
    passedMs_ = nowMs;
    ++number_;
    word = sdv::core::requestWord(number_, static_cast<std::uint8_t>(what));
    return true;
}

}  // namespace sdv::host
