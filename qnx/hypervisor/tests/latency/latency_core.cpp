/* Placement A of the end-to-end latency measurement (docs/studies/S14; C++17): the receiving side of the safety core as a process of the QNX host.
 * It is NOT the safety core; the logic is in latency_core_logic.hpp, shared with the guest's version.
 *   latency_core <priority> [device]
 * Reads standard input, or `device` (for the real gateway: /dev/serusb1), until it ends; publishes into the shared slot of latency_common.hpp. */
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include "../../ui/common/parse.hpp"
#include "latency_core_logic.hpp"

int main(int argc, char** argv)
{
    int priority = 0;
    if (((argc != 2) && (argc != 3)) || !sdv::ui::parseInteger(std::string_view(argv[1]), priority) || (priority < 1)) {
        std::fprintf(stderr, "usage: latency_core <priority> [device]\n");
        return 2;
    }
    int input = STDIN_FILENO;
    if (argc == 3) {
        input = open(argv[2], O_RDONLY);
        if (input < 0) {
            std::fprintf(stderr, "latency_core: cannot open %s\n", argv[2]);
            return 1;
        }
    }
    sdv::latency::StateSlot* const slot = sdv::latency::mapShared<sdv::latency::StateSlot>(sdv::latency::kStateName);
    if (slot == nullptr) {
        std::fprintf(stderr, "latency_core: cannot map the shared state\n");
        return 1;
    }
    if (!sdv::latency::setRealtimePriority(priority)) {
        std::fprintf(stderr, "latency_core: cannot set priority %d\n", priority);
        return 1;
    }

    sdv::latency::CoreLogic core(*slot);
    std::array<std::uint8_t, 256> chunk{};
    for (;;) {
        const ssize_t n = read(input, chunk.data(), chunk.size());
        const std::uint64_t arrivalCycles = sdv::latency::cyclesNow();
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            std::fprintf(stderr, "latency_core: read failed\n");
            break;
        }
        if (n == 0) {
            break;   // the feeder has finished
        }
        for (ssize_t i = 0; i < n; ++i) {
            core.feed(chunk[static_cast<std::size_t>(i)], arrivalCycles);
        }
    }
    core.print();
    return 0;
}
