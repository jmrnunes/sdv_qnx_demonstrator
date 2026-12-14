/* Prints the vehicle state region the safety core publishes, once a second (qnx/safety_core/README.md; C++17). A reader: it maps the region read-only
 * and never writes; the lines are made by state_text.hpp.   state_dump [count]     count readings, default 10 (0 = until stopped) */
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "state_text.hpp"
#include "vehicle_state.hpp"

namespace {

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

}  // namespace

int main(int argc, char** argv)
{
    const long count = (argc > 1) ? std::atol(argv[1]) : 10;
    const int fd = shm_open(sdv::core::kRegionName, O_RDONLY, 0);
    if (fd < 0) {
        std::fprintf(stderr, "state_dump: no region %s (is the safety core running?)\n", sdv::core::kRegionName);
        return 1;
    }
    void* const mapped = mmap(nullptr, sizeof(sdv::core::Region), PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (mapped == MAP_FAILED) {
        std::fprintf(stderr, "state_dump: cannot map the region\n");
        return 1;
    }
    const sdv::core::Region& region = *static_cast<const sdv::core::Region*>(mapped);
    if (!sdv::core::looksValid(region)) {
        std::fprintf(stderr, "state_dump: the region is not one the safety core wrote (magic, version or size differ)\n");
        return 1;
    }
    for (long line = 0; (count == 0) || (line < count); ++line) {
        static char text[sdv::core::kStateTextSize];
        sdv::core::formatState(region, monotonicMs(), text, sizeof(text));
        std::fputs(text, stdout);
        std::fflush(stdout);
        if ((count != 0) && (line + 1 >= count)) {
            break;
        }
        sleep(1);
    }
    return 0;
}
