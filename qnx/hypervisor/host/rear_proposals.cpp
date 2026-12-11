/* See rear_proposals.hpp. */
#include "rear_proposals.hpp"

#include "../../safety_core/rear_request.hpp"

namespace sdv::host {

bool RearRequestFilter::take(std::uint32_t asked, std::uint64_t nowMs, std::uint64_t& word) noexcept
{
    if (fresh_) {
        fresh_ = false;
        seen_ = asked;
        return false;
    }
    if ((asked == seen_) || (asked == 0U) || ((passedMs_ != 0U) && ((nowMs - passedMs_) < kApartMs))) {
        return false;   // nothing new, or too soon: looked at again later
    }
    seen_ = asked;
    const auto angle = static_cast<std::int16_t>(static_cast<std::uint16_t>(asked & 0xFFFFU));
    if ((angle > sdv::core::kRearRequestMaxDeciDeg) || (angle < -sdv::core::kRearRequestMaxDeciDeg)) {
        ++refused_;
        return false;
    }
    passedMs_ = nowMs;
    number_ = (number_ % 0xFFFFU) + 1U;
    word = sdv::core::rearWord(number_, angle, asked >> 16U);
    return true;
}

}  // namespace sdv::host
