/* See hazard_proposals.hpp. */
#include "hazard_proposals.hpp"

#include "../../safety_core/hazard_request.hpp"

namespace sdv::host {

namespace {

constexpr std::uint64_t kApartMs = 200U;

}  // namespace

bool HazardRequestFilter::take(std::uint32_t asked, std::uint64_t nowMs, std::uint32_t& word) noexcept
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
    const std::uint32_t value = asked & 0xFFFFU;
    if (((asked >> 16U) == 0U) || (value > 1U)) {
        return false;
    }
    passedMs_ = nowMs;
    number_ = (number_ % 0xFFFFU) + 1U;
    word = sdv::core::hazardWord(number_, value == 1U);
    return true;
}

}  // namespace sdv::host
