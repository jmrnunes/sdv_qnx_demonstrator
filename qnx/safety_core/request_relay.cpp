/* See request_relay.hpp. */
#include "request_relay.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "control_logic.hpp"
#include "frame.hpp"
#include "sim_signals.hpp"

namespace sdv::core {

namespace {

const TestRequestWord* openRequest() noexcept
{
    const int fd = shm_open(kTestRequestName, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &info) == 0) && (info.st_size >= static_cast<off_t>(sizeof(TestRequestWord)))) {
        mapped = mmap(nullptr, sizeof(TestRequestWord), PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<const TestRequestWord*>(mapped);
}

}  // namespace

std::size_t RequestRelay::due(std::uint64_t nowMs, std::uint32_t counter, std::uint32_t timestampMs, std::uint8_t* out, std::size_t capacity) noexcept
{
    if (request_ == nullptr) {
        if (nowMs < nextAttemptMs_) {
            return 0U;
        }
        nextAttemptMs_ = nowMs + kRetryMs;
        request_ = openRequest();
        if (request_ == nullptr) {
            return 0U;
        }
        seen_ = request_->word.load(std::memory_order_acquire);
    }
    const std::uint32_t word = request_->word.load(std::memory_order_acquire);
    if (word != seen_) {
        seen_ = word;
        left_ = emergency_.take(word) ? 0U : kSends;   // the core's own words are not sent on
        nextSendMs_ = nowMs;
    }
    if ((left_ == 0U) || (nowMs < nextSendMs_)) {
        return 0U;
    }
    --left_;
    nextSendMs_ = nowMs + kBetweenMs;
    sdv::link::Frame frame;
    frame.unit = kUnitCore;
    frame.type = sdv::sim::kTypeTestRequest;
    frame.counter = counter;
    frame.timestampMs = timestampMs;
    frame.length = sdv::sim::kTestRequestLength;
    frame.payload[0] = static_cast<std::uint8_t>(seen_ & 0xFFU);
    frame.payload[1] = static_cast<std::uint8_t>((seen_ >> 8U) & 0xFFU);
    return sdv::link::encodeWire(frame, out, capacity);
}

}  // namespace sdv::core
