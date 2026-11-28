#include "fault_echo.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace sdv::core {

uint16_t FaultEcho::code(uint64_t nowMs) noexcept
{
    if ((report_ == nullptr) && (nowMs >= nextAttemptMs_)) {
        nextAttemptMs_ = nowMs + kRetryMs;
        const int fd = shm_open(sdv::fault::kReportName, O_RDONLY, 0);
        if (fd >= 0) {
            struct stat status{};
            if ((fstat(fd, &status) == 0) && (status.st_size >= static_cast<off_t>(sizeof(sdv::fault::FaultReport)))) {
                void* const mapped = mmap(nullptr, sizeof(sdv::fault::FaultReport), PROT_READ, MAP_SHARED, fd, 0);
                if (mapped != MAP_FAILED) {
                    report_ = static_cast<const sdv::fault::FaultReport*>(mapped);
                }
            }
            close(fd);
        }
    }
    return (report_ != nullptr) ? sdv::fault::noted(*report_, nowMs) : static_cast<uint16_t>(0U);
}

}  // namespace sdv::core
