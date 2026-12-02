/* A stand-in for the gateway that sends simulated vehicle and remote frames on standard output (qnx/safety_core/README.md; C++17), for testing the safety
 * core and the cluster on the Pi when the gateway board is not in its simulation build.
 *   sim_source <seconds> | safety_core - 50
 * Vehicle state (type 1), motion (type 5) and remote demands (type 3) every 30 ms, the vehicle's drive state (type 2) every 60 ms; one counter per unit, the sender's
 * milliseconds since it started. The signals are esp32/common/sim_signals.hpp, the same code the gateway runs in its simulation build. */
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "frame.hpp"
#include "sim_signals.hpp"

namespace {

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

bool sendFrame(const sdv::link::Frame& frame)
{
    uint8_t wire[sdv::link::kMaxWireSize];
    const size_t size = sdv::link::encodeWire(frame, wire, sizeof(wire));
    return (size != 0U) && (write(STDOUT_FILENO, wire, size) == static_cast<ssize_t>(size));
}

constexpr uint32_t kPeriodMs = 30U;   // as the simulated vehicle and remote of the injector board (sim_node.hpp)

}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::fprintf(stderr, "usage: sim_source <seconds>\n");
        return 2;
    }
    const long seconds = std::atol(argv[1]);
    const uint64_t startMs = monotonicMs();
    uint32_t counterVehicle = 0U;
    uint32_t counterRemote = 0U;
    uint64_t tick = 0U;
    for (;;) {
        const uint64_t dueMs = startMs + (tick * kPeriodMs);
        while (monotonicMs() < dueMs) {
            usleep(1000);
        }
        const uint32_t senderMs = static_cast<uint32_t>(dueMs - startMs);
        if ((seconds > 0) && (senderMs >= (static_cast<uint32_t>(seconds) * 1000U))) {
            break;
        }
        sdv::link::Frame state = sdv::sim::vehicleState(senderMs);
        state.counter = counterVehicle++;
        sdv::link::Frame demands = sdv::sim::remoteDemands(senderMs);
        demands.counter = counterRemote++;
        bool ok = sendFrame(state) && sendFrame(demands);
        sdv::link::Frame motion = sdv::sim::vehicleMotion(senderMs);
        motion.counter = counterVehicle++;
        ok = sendFrame(motion) && ok;
        if ((tick % 2U) == 0U) {
            sdv::link::Frame drive = sdv::sim::vehicleDrive(senderMs);
            drive.counter = counterVehicle++;
            ok = sendFrame(drive) && ok;
        }
        if (!ok) {
            break;   // the reader went away
        }
        ++tick;
    }
    return 0;
}
