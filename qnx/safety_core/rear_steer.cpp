/* See rear_steer.hpp. */
#include "rear_steer.hpp"

#include "rear_request.hpp"

namespace sdv::core {

void RearSteer::noteMotion(std::uint32_t counter, std::uint64_t arrivedMs) noexcept
{
    if (haveMotion_ && (counter == lastMotion_)) {
        return;
    }
    haveMotion_ = true;
    lastMotion_ = counter;
    arrivals_[next_] = Arrival{counter, arrivedMs};
    next_ = (next_ + 1U) % kMotionHistory;
}

bool RearSteer::arrival(std::uint32_t counter, std::uint64_t& atMs) const noexcept
{
    for (std::size_t back = 1U; back <= kMotionHistory; ++back) {   // newest first: after a sender restart a counter can be there twice
        const Arrival& known = arrivals_[(next_ + kMotionHistory - back) % kMotionHistory];
        if ((known.atMs != 0U) && ((known.counter & 0xFFFFU) == counter)) {
            atMs = known.atMs;
            return true;
        }
    }
    return false;
}

bool RearSteer::take(std::uint64_t word, std::uint64_t nowMs) noexcept
{
    if (!seenWord_) {
        seenWord_ = true;
        word_ = word;
        return false;
    }
    if ((word == word_) || (word == 0U)) {
        return false;
    }
    const std::uint32_t before = rearNumber(word_);
    const std::uint32_t number = rearNumber(word);
    word_ = word;
    ++report_.requests;
    if (before != 0U) {
        const std::uint32_t expected = (before % 0xFFFFU) + 1U;   // the host's numbers run 1 to 0xFFFF
        const std::uint32_t skipped = (number >= expected) ? (number - expected) : ((number + 0xFFFFU) - expected);
        report_.gaps += skipped;
    }
    report_.requestedDeciDeg = rearAngle(word);
    std::uint64_t atMs = 0U;
    if (!arrival(rearSource(word), atMs) || (atMs > nowMs)) {
        ++report_.unmatched;   // computed from a sample the core no longer remembers, or never had
        return true;
    }
    const std::uint64_t age = nowMs - atMs;
    const std::uint32_t ageMs = (age > 0xFFFFFFFFU) ? 0xFFFFFFFFU : static_cast<std::uint32_t>(age);
    report_.ageLastMs = ageMs;
    report_.ageMaxMs = (ageMs > report_.ageMaxMs) ? ageMs : report_.ageMaxMs;
    report_.ageSumMs += ageMs;
    if (age > kRearRequestMaxAgeMs) {
        ++report_.late;
    }
    return true;
}

}  // namespace sdv::core
