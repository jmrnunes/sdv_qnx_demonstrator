#include "injector.hpp"

namespace sdv::injection {

namespace {

constexpr std::uint8_t kVehicleUnit = 1U;
constexpr std::uint8_t kRemoteUnit = 2U;
/* The vehicle sends one frame, type 1: a byte of which parts are usable, then the state, the motion and the drive state (docs/architecture/link_frame.md). A test that
 * silences the motion or the drive state clears that part's bit, so the receiver does not take it, while the rest of the frame goes on arriving. */
constexpr std::uint8_t kVehicleType = 1U;
constexpr std::uint8_t kVehicleLength = 38U;
constexpr std::uint8_t kPartMotion = 0x02U;
constexpr std::uint8_t kPartDrive = 0x04U;
constexpr std::size_t kMotionOffset = 12U;
constexpr std::size_t kMotionLength = 19U;
constexpr std::size_t kDriveOffset = 31U;
constexpr std::size_t kDriveLength = 7U;
constexpr std::uint8_t kUnknownType = 99U;

bool matches(Target target, const sdv::link::Frame& frame) noexcept
{
    switch (target) {
        case Target::Vehicle:
            return frame.unit == kVehicleUnit;
        case Target::VehicleDrive:
        case Target::VehicleMotion:
            return (frame.unit == kVehicleUnit) && (frame.type == kVehicleType);
        case Target::Remote:
            break;
    }
    return frame.unit == kRemoteUnit;
}

/* Takes one part out of a vehicle frame: its bit cleared and its bytes zero. */
void silencePart(sdv::link::Frame& frame, std::uint8_t part, std::size_t offset, std::size_t length) noexcept
{
    frame.payload[0] = static_cast<std::uint8_t>(frame.payload[0] & static_cast<std::uint8_t>(~part));
    for (std::size_t k = 0U; k < length; ++k) {
        frame.payload[offset + k] = 0U;
    }
}

std::uint32_t back(std::uint32_t value, std::uint32_t by) noexcept
{
    return (value > by) ? (value - by) : 0U;
}

}  // namespace

bool Injector::prepare(std::uint16_t testId, std::uint32_t nowMs) noexcept
{
    const Test* const test = findTest(testId);
    if ((test == nullptr) || (running(nowMs) != nullptr)) {
        return false;
    }
    prepared_ = test;
    preparedMs_ = nowMs;
    test_ = nullptr;
    return true;
}

bool Injector::start(std::uint16_t testId, std::uint32_t nowMs) noexcept
{
    const Test* const test = findTest(testId);
    if ((test == nullptr) || (running(nowMs) != nullptr)) {
        return false;
    }
    if (prepared_ != test) {
        prepared_ = test;
        preparedMs_ = back(nowMs, kRestMs);   // started without a preparation: the situation is taken as set
    }
    test_ = test;
    startedMs_ = nowMs;
    corruptedOne_ = false;
    affected_ = 0U;
    heldFirst_ = 0U;
    heldCount_ = 0U;
    return true;
}

void Injector::release() noexcept
{
    prepared_ = nullptr;
    test_ = nullptr;
}

const Test* Injector::running(std::uint32_t nowMs) const noexcept
{
    return ((test_ != nullptr) && ((nowMs - startedMs_) < test_->durationMs)) ? test_ : nullptr;
}

bool Injector::inputs(std::uint32_t nowMs, Inputs& out) const noexcept
{
    if (prepared_ == nullptr) {
        return false;
    }
    out = Inputs{};
    const Test* const test = running(nowMs);
    if (test != nullptr) {
        const bool later = (test->switchMs != 0U) && ((nowMs - startedMs_) >= test->switchMs);
        out.demands = later ? test->second : test->first;
        const std::uint32_t since = nowMs - startedMs_;
        if ((test->pumps != 0U) && (since >= test->pumpFromMs)) {
            const std::uint32_t pumping = since - test->pumpFromMs;
            if ((pumping < (static_cast<std::uint32_t>(test->pumps) * 2U * kPumpMs)) && ((pumping % (2U * kPumpMs)) < kPumpMs)) {
                out.demands.throttlePct = test->pumpPct;
            }
        }
        const std::uint32_t elapsed = nowMs - startedMs_;
        const bool wrong = (elapsed >= test->sensorFromMs) && ((test->sensorForMs == 0U) || (elapsed < (static_cast<std::uint32_t>(test->sensorFromMs) + test->sensorForMs)));
        out.sensor = wrong ? test->sensor : Sensor::AsModelled;
        const bool changing = (elapsed >= test->motionFromMs) && ((test->motionForMs == 0U) || (elapsed < (static_cast<std::uint32_t>(test->motionFromMs) + test->motionForMs)));
        out.motion = changing ? test->motion : Motion::AsModelled;
        out.elapsedMs = changing ? (elapsed - test->motionFromMs) : 0U;
        out.secondPulse = (test->pulseMs != 0U) && (((elapsed / test->pulseMs) % 2U) != 0U);
        return true;
    }
    out.demands = prepared_->before;
    if ((test_ == nullptr) && ((nowMs - preparedMs_) < kRestMs)) {
        out.demands.throttlePct = 0U;
        out.demands.brakePct = 100U;
    }
    return true;
}

std::uint16_t Injector::activeTest(std::uint32_t nowMs) const noexcept
{
    const Test* const test = running(nowMs);
    return (test != nullptr) ? test->id : static_cast<std::uint16_t>(0U);
}

/* Takes the frame into the ring and gives out the oldest one that has waited long enough. */
bool Injector::delay(const Packet& packet, std::uint32_t nowMs, Packet& out) noexcept
{
    if (heldCount_ < kHeldCount) {
        Held& slot = held_[(heldFirst_ + heldCount_) % kHeldCount];
        slot.packet = packet;
        slot.dueMs = nowMs + kDelayMs;
        ++heldCount_;
        ++affected_;
    }
    if ((heldCount_ == 0U) || (nowMs < held_[heldFirst_].dueMs)) {
        return false;
    }
    out = held_[heldFirst_].packet;
    heldFirst_ = (heldFirst_ + 1U) % kHeldCount;
    --heldCount_;
    return true;
}

bool Injector::apply(sdv::link::Frame frame, std::uint32_t nowMs, Packet& out) noexcept
{
    const Test* const test = running(nowMs);
    frame.testTag = activeTest(nowMs);
    const bool targeted = (test != nullptr) && matches(test->target, frame) && ((nowMs - startedMs_) >= test->faultFromMs);
    Fault fault = targeted ? test->fault : Fault::None;
    if ((fault == Fault::Silence) && (frame.length == kVehicleLength) && ((test->target == Target::VehicleDrive) || (test->target == Target::VehicleMotion))) {
        if (test->target == Target::VehicleMotion) {
            silencePart(frame, kPartMotion, kMotionOffset, kMotionLength);
        } else {
            silencePart(frame, kPartDrive, kDriveOffset, kDriveLength);
        }
        ++affected_;
        fault = Fault::None;   // the frame itself goes on its way
    }
    Packet* const lastGood = ((frame.unit >= 1U) && (frame.unit <= kUnits)) ? &lastGood_[frame.unit - 1U] : nullptr;

    const bool inGap = (fault == Fault::Gaps) && (test->periodMs != 0U) && (((nowMs - startedMs_) % test->periodMs) < test->gapMs);
    if ((fault == Fault::Silence) || inGap) {
        ++affected_;
        return false;
    }
    if ((fault == Fault::Repeat) && (lastGood != nullptr) && (lastGood->size != 0U)) {
        ++affected_;
        out = *lastGood;
        return true;
    }
    if (fault == Fault::Replay) {
        frame.counter = back(frame.counter, kReplayCounters);
        frame.timestampMs = back(frame.timestampMs, kReplayMs);
        ++affected_;
    }
    if (fault == Fault::Malform) {
        if ((frame.counter % 2U) == 0U) {
            frame.type = kUnknownType;
        } else if (frame.length != 0U) {
            --frame.length;
        }
        ++affected_;
    }
    out.size = sdv::link::encodeRaw(frame, out.bytes.data(), out.bytes.size());
    if (out.size == 0U) {
        return false;
    }
    if ((fault == Fault::Corrupt) || ((fault == Fault::CorruptOne) && !corruptedOne_)) {
        out.bytes[sdv::link::kHeaderSize] ^= 0x01U;   // the first byte after the header, after the check value was made: the receiver's check fails
        corruptedOne_ = true;
        ++affected_;
        return true;
    }
    if (fault == Fault::Delay) {
        const Packet now = out;
        return delay(now, nowMs, out);
    }
    if ((lastGood != nullptr) && (fault == Fault::None)) {
        *lastGood = out;
    }
    return true;
}

}  // namespace sdv::injection
