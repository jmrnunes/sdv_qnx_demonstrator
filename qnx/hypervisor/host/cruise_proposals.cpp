/* See cruise_proposals.hpp. */
#include "cruise_proposals.hpp"

#include "../../safety_core/cruise_request.hpp"
#include "../tests/shm_vehicle.h"

namespace sdv::host {

namespace {

constexpr std::uint64_t kApartMs = 200U;

}  // namespace

bool CruiseProposalFilter::take(std::uint32_t asked, std::uint64_t nowMs, std::uint32_t& word) noexcept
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
    const std::uint32_t what = (asked >> 8U) & 0xFFU;
    if ((asked == 0U) || (what > SHM_CRUISE_SPEED)) {
        return false;
    }
    passedMs_ = nowMs;
    number_ = (number_ % 0xFFFFU) + 1U;
    word = sdv::core::cruiseWord(number_, static_cast<sdv::core::CruiseAsk>(what), static_cast<std::uint8_t>(asked & 0xFFU));
    return true;
}

}  // namespace sdv::host
