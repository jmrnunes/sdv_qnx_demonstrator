/* See rear_port.hpp. */
#include "rear_port.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace sdv::core {

namespace {

const RearRequestWord* openRequest() noexcept
{
    const int fd = shm_open(kRearRequestName, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &info) == 0) && (info.st_size >= static_cast<off_t>(sizeof(RearRequestWord)))) {
        mapped = mmap(nullptr, sizeof(RearRequestWord), PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<const RearRequestWord*>(mapped);
}

}  // namespace

void RearPort::poll(std::uint64_t nowMs, RearSteer& rear) noexcept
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
    static_cast<void>(rear.take(request_->word.load(std::memory_order_acquire), nowMs));
}

}  // namespace sdv::core
