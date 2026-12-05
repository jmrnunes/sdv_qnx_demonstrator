/* See cruise_port.hpp. */
#include "cruise_port.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace sdv::core {

namespace {

const CruiseRequestWord* openRequest() noexcept
{
    const int fd = shm_open(kCruiseRequestName, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &info) == 0) && (info.st_size >= static_cast<off_t>(sizeof(CruiseRequestWord)))) {
        mapped = mmap(nullptr, sizeof(CruiseRequestWord), PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<const CruiseRequestWord*>(mapped);
}

}  // namespace

void CruisePort::poll(std::uint64_t nowMs, CruiseControl& cruise) noexcept
{
    if (request_ == nullptr) {
        if (nowMs < nextAttemptMs_) {
            return;
        }
        nextAttemptMs_ = nowMs + kRetryMs;
        request_ = openRequest();
        if (request_ == nullptr) {
            return;
        }
    }
    CruiseAsk what = CruiseAsk::Off;
    std::uint8_t kmh = 0U;
    if (proposals_.take(request_->word.load(std::memory_order_acquire), what, kmh)) {
        cruise.propose(what, kmh);
    }
}

}  // namespace sdv::core
