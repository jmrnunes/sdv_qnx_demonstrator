/* The safety core, version 1, as a process on the QNX host (qnx/safety_core/README.md; C++17).
 *   safety_core <input> [priority [seconds]]
 *   input     the byte stream of the gateway, normally /dev/serusb1 (opened once and kept open), or `-` for standard input (a test stream)
 *   priority  SCHED_FIFO priority of the process (QNX 1..255); without it the process keeps the priority it was started with
 *   seconds   stop after this long (0 or missing: until the input ends or the process is stopped)
 * Reads the stream, checks every frame, publishes the accepted state into the shared region /sdv_vehicle_state (vehicle_state.hpp) and prints its
 * counters every 5 seconds and once at the end. When the input is a device, the core also answers: it writes a drive command (at once on new motion data, else every 30 ms: CommandTiming) (control_logic.hpp)
 * to the same port, which is the gateway's way to the vehicle and its heartbeat. With `-` (a test stream) nothing is written. The device is read continuously: a port left unread overflows its driver buffer and later returns
 * repeated frames (esp32/README.md), so the loop never does anything slow between reads. */
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <termios.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <new>

#include "assist.hpp"
#include "body_controls.hpp"
#include "calibration_values.hpp"
#include "control_logic.hpp"
#include "cruise_port.hpp"
#include "hazard_port.hpp"
#include "rear_port.hpp"
#include "rear_steer.hpp"
#include "speed_shown.hpp"
#ifdef SDV_FAULT_INJECTION
#include "fault_echo.hpp"
#include "request_relay.hpp"
#endif
#include "safety_core.hpp"
#include "vehicle_state.hpp"

namespace {

using sdv::core::Region;

constexpr int kPollTimeoutMs = 10;   // the longest wait for data; shorter when the command's timer is nearer
constexpr uint64_t kReportPeriodMs = 5000U;
constexpr size_t kReadSize = 256U;

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

/* Creates (or opens) the region, makes it the right size, maps it for writing and initialises it. nullptr on failure. */
Region* createRegion()
{
    const int fd = shm_open(sdv::core::kRegionName, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        std::fprintf(stderr, "safety_core: cannot open the region %s (%s)\n", sdv::core::kRegionName, std::strerror(errno));
        return nullptr;
    }
    if (ftruncate(fd, static_cast<off_t>(sizeof(Region))) != 0) {
        std::fprintf(stderr, "safety_core: cannot size the region (%s)\n", std::strerror(errno));
        close(fd);
        return nullptr;
    }
    void* const mapped = mmap(nullptr, sizeof(Region), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (mapped == MAP_FAILED) {
        std::fprintf(stderr, "safety_core: cannot map the region (%s)\n", std::strerror(errno));
        return nullptr;
    }
    Region* const region = new (mapped) Region();   // a fresh, zeroed region, also when an earlier run left one behind
    sdv::core::initialise(*region);
    return region;
}

void report(const Region& region, const char* label)
{
    const auto& counters = region.counters;
    std::printf("safety_core %s: %llu bytes, %llu accepted, %llu frames missing, %llu sender restarts, %llu commands sent (%llu failed, last mode %u)", label,
                static_cast<unsigned long long>(counters.bytesRead.load()), static_cast<unsigned long long>(counters.accepted.load()),
                static_cast<unsigned long long>(counters.framesMissing.load()), static_cast<unsigned long long>(counters.senderRestarts.load()),
                static_cast<unsigned long long>(counters.commandsSent.load()), static_cast<unsigned long long>(counters.commandWriteFailures.load()),
                static_cast<unsigned>(counters.commandMode.load()));
    for (size_t i = 0U; i < sdv::core::kRejectCount; ++i) {
        const uint64_t count = counters.rejected[i].load();
        if (count != 0U) {
            std::printf(", refused %llu [%s]", static_cast<unsigned long long>(count), sdv::core::rejectName(static_cast<sdv::core::Reject>(i)));
        }
    }
    std::printf("\n");
    std::fflush(stdout);
}

/* The gateway's port as a plain byte pipe: raw (no echo, no line editing, no newline translation, no signals), 8 bits, the gateway's speed, the modem lines
 * ignored. Without this the port keeps the terminal settings the driver starts with, which are made for a person typing, not for frames. */
constexpr speed_t kGatewayBaud = 921600;   // as esp32/gateway/src/main.cpp

bool configureGatewayPort(int fd)
{
    termios line{};
    if (tcgetattr(fd, &line) != 0) {
        return false;
    }
    cfmakeraw(&line);
    line.c_cflag |= (CLOCAL | CREAD);
    line.c_cc[VMIN] = 0;
    line.c_cc[VTIME] = 0;
    if ((cfsetispeed(&line, kGatewayBaud) != 0) || (cfsetospeed(&line, kGatewayBaud) != 0) || (tcsetattr(fd, TCSANOW, &line) != 0)) {
        return false;
    }
    return tcflush(fd, TCIOFLUSH) == 0;
}

}  // namespace

int main(int argc, char** argv)
{
    if ((argc < 2) || (argc > 4)) {
        std::fprintf(stderr, "usage: safety_core <input|-> [priority [seconds]]\n");
        return 2;
    }
    const int priority = (argc > 2) ? std::atoi(argv[2]) : 0;
    const long seconds = (argc > 3) ? std::atol(argv[3]) : 0;

    const bool isDevice = std::strcmp(argv[1], "-") != 0;
    const int inputFd = isDevice ? open(argv[1], O_RDWR | O_NONBLOCK) : STDIN_FILENO;   // read and write; a write that would block is counted, never waited for
    if (inputFd < 0) {
        std::fprintf(stderr, "safety_core: cannot open %s (%s)\n", argv[1], std::strerror(errno));
        return 1;
    }
    if (isDevice && !configureGatewayPort(inputFd)) {
        std::fprintf(stderr, "safety_core: cannot set %s raw at %u baud (%s)\n", argv[1], static_cast<unsigned>(kGatewayBaud), std::strerror(errno));
        return 1;
    }
    Region* const region = createRegion();
    if (region == nullptr) {
        return 1;
    }
    if (priority > 0) {
        sched_param param{};
        param.sched_priority = priority;
        if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) != 0) {
            std::fprintf(stderr, "safety_core: cannot set priority %d (%s)\n", priority, std::strerror(errno));
            return 1;
        }
    }

    region->counters.pid.store(static_cast<uint32_t>(getpid()), std::memory_order_release);
    static Region own;   // what the core decides from: the process's own memory, which no other program maps
    sdv::core::SafetyCore core(own, *region);
    sdv::core::Assist assist;
    sdv::core::BodyControls body;
    sdv::core::HazardPort hazardPort;   // the infotainment's hazard button
    sdv::core::CruiseControl cruise;
    sdv::core::SpeedShown shownSpeed;   // the averaged speed for the cluster, computed as cruise control and emergency braking compute theirs
    sdv::core::CruisePort cruisePort;
    sdv::core::RearSteer rear;
    sdv::core::RearPort rearPort;
    sdv::core::DecisionMemory memory;
    std::printf("safety_core: calibration: %u of %u parameters are guesses, not measured\n", static_cast<unsigned>(sdv::calibration::kGuessCount),
                static_cast<unsigned>(sdv::calibration::kParameterCount));
    std::array<uint8_t, kReadSize> chunk{};
    const uint64_t startMs = monotonicMs();
    uint64_t nextReportMs = startMs + kReportPeriodMs;
    sdv::core::CommandTiming timing(startMs);
    uint32_t commandCounter = 0U;
#ifdef SDV_FAULT_INJECTION
    sdv::core::FaultEcho faultEcho;
    sdv::core::RequestRelay requests;
    std::printf("safety_core: development build, with the fault injection's test code and fault report\n");
#endif
    for (;;) {
        pollfd waiting{inputFd, POLLIN, 0};
        const uint64_t untilTimer = isDevice ? timing.waitMs(monotonicMs()) : static_cast<uint64_t>(kPollTimeoutMs);
        const int timeout = (untilTimer < static_cast<uint64_t>(kPollTimeoutMs)) ? static_cast<int>(untilTimer) : kPollTimeoutMs;
        const int ready = poll(&waiting, 1, timeout);
        if ((ready < 0) && (errno != EINTR)) {
            std::fprintf(stderr, "safety_core: poll failed (%s)\n", std::strerror(errno));
            break;
        }
        if (ready > 0) {
            const ssize_t got = read(inputFd, chunk.data(), chunk.size());
            if (got < 0) {
                if ((errno == EINTR) || (errno == EAGAIN)) {
                    continue;
                }
                std::fprintf(stderr, "safety_core: read failed (%s)\n", std::strerror(errno));
                break;
            }
            if (got == 0) {
                break;   // the stream ended (a file or a pipe; a device does not end)
            }
            const uint64_t arrivedMs = monotonicMs();
            for (ssize_t i = 0; i < got; ++i) {
                core.feed(chunk[static_cast<size_t>(i)], arrivedMs);
            }
        }
        const uint64_t nowMs = monotonicMs();
        if (isDevice && timing.due(nowMs, own.motion.sequence.load(std::memory_order_relaxed))) {
            sdv::core::Decision decision = sdv::core::decide(own, nowMs, memory);
            sdv::core::MotionState motion;
            uint64_t motionAtMs = 0U;
            if (sdv::core::readConsistent(own.motion, motion, motionAtMs)) {
                rear.noteMotion(motion.counter, motionAtMs);   // before the request, which may name this very sample
            }
            rearPort.poll(nowMs, rear);
            const int16_t rearAngle = rear.step(nowMs, decision.mode == sdv::core::CommandMode::Normal);
            sdv::core::publish(region->rear, rear.report(), nowMs);
#ifdef SDV_FAULT_INJECTION
            assist.setEmergencyOff(requests.emergencyOff());   // switched off from the Logs application, for recordings
#endif
            assist.apply(own, nowMs, rearAngle, decision.command);   // the stability control may override the rear angle
            hazardPort.poll(nowMs, body);
            body.apply(own, nowMs, decision.command);
            const sdv::core::AssistReport assisted = assist.report(decision.command);
            sdv::core::publish(region->assist, assisted, nowMs);
            cruisePort.poll(nowMs, cruise);
            cruise.apply(own, nowMs, decision.mode, assisted, decision.command);
            sdv::core::publish(region->cruise, cruise.report(), nowMs);
            sdv::core::publish(region->speed, shownSpeed.report(own, nowMs), nowMs);
            sdv::core::LightsReport lights;
            lights.lights = sdv::core::commandedLights(decision.command);   // after every step that may change the command
            sdv::core::publish(region->lights, lights, nowMs);
            std::array<uint8_t, sdv::link::kMaxWireSize> wire{};
            uint16_t testTag = 0U;
#ifdef SDV_FAULT_INJECTION
            testTag = faultEcho.code(nowMs);   // only into the tag of the frame: the command does not depend on it
#endif
            const size_t size = sdv::core::encodeCommand(decision.command, commandCounter++, static_cast<uint32_t>(nowMs - startMs), wire.data(), wire.size(), testTag);
            region->counters.commandMode.store(static_cast<uint32_t>(decision.mode), std::memory_order_relaxed);
            if ((size != 0U) && (write(inputFd, wire.data(), size) == static_cast<ssize_t>(size))) {
                region->counters.commandsSent.store(region->counters.commandsSent.load(std::memory_order_relaxed) + 1U, std::memory_order_relaxed);
            } else {
                region->counters.commandWriteFailures.store(region->counters.commandWriteFailures.load(std::memory_order_relaxed) + 1U, std::memory_order_relaxed);
            }
#ifdef SDV_FAULT_INJECTION
            std::array<uint8_t, sdv::link::kMaxWireSize> asked{};   // a request of the infotainment to run the fault injection, passed on to the vehicle
            const size_t request = requests.due(nowMs, commandCounter, static_cast<uint32_t>(nowMs - startMs), asked.data(), asked.size());
            if (request != 0U) {
                ++commandCounter;
                static_cast<void>(write(inputFd, asked.data(), request));
            }
#endif
        }
        if (nowMs >= nextReportMs) {
            report(*region, "running");
            nextReportMs = nowMs + kReportPeriodMs;
        }
        if ((seconds > 0) && (nowMs >= (startMs + (static_cast<uint64_t>(seconds) * 1000U)))) {
            break;
        }
    }
    report(*region, "final");
    return 0;
}
