#include "injector.hpp"

namespace sdv::injection {

bool Injector::start(std::uint16_t testId, std::uint32_t nowMs) noexcept
{
    const Test* const test = findTest(testId);
    if ((test == nullptr) || (running(nowMs) != nullptr)) {
        return false;
    }
    test_ = test;
    startedMs_ = nowMs;
    corruptedOne_ = false;
    affected_ = 0U;
    return true;
}

const Test* Injector::running(std::uint32_t nowMs) const noexcept
{
    return ((test_ != nullptr) && ((nowMs - startedMs_) < test_->durationMs)) ? test_ : nullptr;
}

std::uint16_t Injector::activeTest(std::uint32_t nowMs) const noexcept
{
    const Test* const test = running(nowMs);
    return (test != nullptr) ? test->id : static_cast<std::uint16_t>(0U);
}

bool Injector::apply(sdv::link::Frame frame, std::uint32_t nowMs, Packet& out) noexcept
{
    const Test* const test = running(nowMs);
    frame.testTag = activeTest(nowMs);
    const bool targeted = (test != nullptr) && (frame.unit == static_cast<std::uint8_t>(test->target));
    Packet* const lastGood = ((frame.unit >= 1U) && (frame.unit <= kTargets)) ? &lastGood_[frame.unit - 1U] : nullptr;

    if (targeted && (test->fault == Fault::Silence)) {
        ++affected_;
        return false;
    }
    if (targeted && (test->fault == Fault::Repeat) && (lastGood != nullptr) && (lastGood->size != 0U)) {
        ++affected_;
        out = *lastGood;
        return true;
    }
    out.size = sdv::link::encodeRaw(frame, out.bytes.data(), out.bytes.size());
    if (out.size == 0U) {
        return false;
    }
    if (targeted && ((test->fault == Fault::Corrupt) || ((test->fault == Fault::CorruptOne) && !corruptedOne_))) {
        out.bytes[sdv::link::kHeaderSize] ^= 0x01U;   // the first byte after the header, after the check value was made: the receiver's check fails
        corruptedOne_ = true;
        ++affected_;
        return true;
    }
    if (lastGood != nullptr) {
        *lastGood = out;
    }
    return true;
}

}  // namespace sdv::injection
