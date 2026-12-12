/* See hazard_port.hpp. */
#include "hazard_port.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace sdv::core {

namespace {

const HazardRequestWord* openRequest() noexcept
{
    const int fd = shm_open(kHazardRequestName, O_RDONLY, 0);
    if (fd < 0) {
        return nullptr;
    }
    struct stat info{};
    void* mapped = MAP_FAILED;
    if ((fstat(fd, &info) == 0) && (info.st_size >= static_cast<off_t>(sizeof(HazardRequestWord)))) {
        mapped = mmap(nullptr, sizeof(HazardRequestWord), PROT_READ, MAP_SHARED, fd, 0);
    }
    close(fd);
    return (mapped == MAP_FAILED) ? nullptr : static_cast<const HazardRequestWord*>(mapped);
}

}  // namespace

void HazardPort::poll(std::uint64_t nowMs, BodyControls& body) noexcept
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
    bool on = false;
    if (requests_.take(request_->word.load(std::memory_order_acquire), on)) {
        body.askHazard(on);
    }
}

}  // namespace sdv::core
