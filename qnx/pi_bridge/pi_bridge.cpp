/* pi_bridge: the gateway's failsafe, done on the Pi instead. It reads the gateway ESP32's USB port, turns each remote frame (unit 2, type 3) at once into a
 * drive command (unit 3, type 4; the same mapping the gateway's failsafe uses, esp32/common/failsafe_relay.hpp, error code 0), writes it to the gateway, which
 * puts it on the air for the truck, and reads the truck's frames (unit 1) back. Nothing else: no safety core, no shared memory.
 *
 * Usage: pi_bridge <port> <seconds> [baud]    (default /dev/serusb1, 60, 921600). The port is set raw (8N1, no echo, no translation).
 *
 * Measured, printed once a second and as a total at the end:
 *   - per sender (remote, truck, gateway status): frames, missing (counter gaps), the longest gap between two frames, and the worst extra delay: arrival time
 *     minus the sender's timestamp, above the smallest such difference seen (the clocks are not synchronised, so a constant delay is not seen, a varying one is);
 *   - the commands written: how many, failed writes, the longest write call, the longest time from a remote frame's arrival to its command written;
 *   - round trip, when the remote's steering changes: from the remote frame with the new steering to the first truck frame whose applied front angle
 *     (motion part) matches it;
 *   - the gateway's own status (type 16): frames from the Pi, new ones sent on the air, dropped, waits seen. */
#include <fcntl.h>
#include <poll.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

#include "failsafe_relay.hpp"
#include "frame.hpp"
#include "sim_signals.hpp"

namespace {

namespace link = sdv::link;
namespace sim = sdv::sim;

uint64_t nowUs()
{
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return static_cast<uint64_t>(t.tv_sec) * 1000000U + static_cast<uint64_t>(t.tv_nsec) / 1000U;
}

struct Sender {
    bool seen = false;
    int64_t quickestMs = 0;
    uint32_t lastCounter = 0;
    uint64_t lastAtUs = 0;
    uint32_t frames = 0, missing = 0, totalFrames = 0, totalMissing = 0;
    uint64_t worstGapUs = 0, totalWorstGapUs = 0;
    int64_t worstExtraMs = 0, totalWorstExtraMs = 0;
    uint32_t gapsOver500 = 0;

    void heard(const link::Frame& f, uint64_t atUs)
    {
        const int64_t d = static_cast<int64_t>(atUs / 1000U) - static_cast<int64_t>(f.timestampMs);
        if (!seen || (d < quickestMs)) {
            quickestMs = d;
        }
        if (seen) {
            if (f.counter > lastCounter) {
                missing += f.counter - lastCounter - 1U;
                totalMissing += f.counter - lastCounter - 1U;
            }
            const uint64_t gap = atUs - lastAtUs;
            worstGapUs = (gap > worstGapUs) ? gap : worstGapUs;
            totalWorstGapUs = (gap > totalWorstGapUs) ? gap : totalWorstGapUs;
            gapsOver500 += (gap > 500000U) ? 1U : 0U;
        }
        const int64_t extra = d - quickestMs;
        worstExtraMs = (extra > worstExtraMs) ? extra : worstExtraMs;
        totalWorstExtraMs = (extra > totalWorstExtraMs) ? extra : totalWorstExtraMs;
        seen = true;
        lastCounter = f.counter;
        lastAtUs = atUs;
        ++frames;
        ++totalFrames;
    }
    void print(const char* name) const
    {
        std::printf("  | %s %2u fr, miss %u, gap %4.0f ms, extra %4lld ms", name, frames, missing, static_cast<double>(worstGapUs) / 1000.0,
                    static_cast<long long>(worstExtraMs));
    }
    void window()
    {
        frames = missing = 0;
        worstGapUs = 0;
        worstExtraMs = 0;
    }
};

/* QNX takes the speed as the number itself; Linux wants its named constant (for the laptop build used to check the program). */
speed_t lineSpeed(speed_t baud)
{
#ifdef __QNX__
    return baud;
#else
    return (baud == 921600) ? B921600 : ((baud == 115200) ? B115200 : B9600);
#endif
}

bool configure(int fd, speed_t baud)
{
    termios line{};
    if (tcgetattr(fd, &line) != 0) {
        return false;
    }
    cfmakeraw(&line);
    line.c_cflag |= (CLOCAL | CREAD);
    line.c_cc[VMIN] = 0;
    line.c_cc[VTIME] = 0;
    if ((cfsetispeed(&line, lineSpeed(baud)) != 0) || (cfsetospeed(&line, lineSpeed(baud)) != 0) || (tcsetattr(fd, TCSANOW, &line) != 0)) {
        return false;
    }
    return tcflush(fd, TCIOFLUSH) == 0;
}

}  // namespace

int main(int argc, char** argv)
{
    const char* port = (argc > 1) ? argv[1] : "/dev/serusb1";
    const int seconds = (argc > 2) ? std::atoi(argv[2]) : 60;
    const speed_t baud = (argc > 3) ? static_cast<speed_t>(std::atol(argv[3])) : 921600;
    const int fd = open(port, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if ((fd < 0) || !configure(fd, baud)) {
        std::perror("pi_bridge: port");
        return 1;
    }
    sdv::esp32::FailsafeRelay relay;
    Sender remote, truck, gateway;
    std::array<uint8_t, 512> chunk{};
    std::array<uint8_t, link::kMaxWireSize> wire{};
    std::array<uint8_t, link::kMaxRawSize> raw{};
    size_t used = 0;
    uint32_t bad = 0, written = 0, writeFailed = 0, totalWritten = 0, totalWriteFailed = 0, commandCounter = 0;
    uint64_t worstWriteUs = 0, worstTurnUs = 0, totalWorstWriteUs = 0, totalWorstTurnUs = 0;
    int8_t lastSteering = 0;
    bool waitingRoundTrip = false;
    uint64_t roundTripFromUs = 0;
    float roundTripTarget = 0.0F;
    uint32_t roundTrips = 0;
    uint64_t worstRoundTripUs = 0, sumRoundTripUs = 0;
    uint32_t gsFromPi = 0, gsToRadio = 0, gsDropped = 0, gsPiMissing = 0, gsPiLongGaps = 0, gsLongestWait = 0;
    const uint64_t startUs = nowUs();
    uint64_t nextPrintUs = startUs + 1000000U;
    std::printf("pi_bridge %s at %u baud for %d s: remote -> command -> gateway -> truck, truck read back\n", port, static_cast<unsigned>(baud), seconds);
    while (nowUs() - startUs < static_cast<uint64_t>(seconds) * 1000000U) {
        pollfd p{fd, POLLIN, 0};
        if (poll(&p, 1, 10) > 0) {
            const ssize_t got = read(fd, chunk.data(), chunk.size());
            const uint64_t atUs = nowUs();
            for (ssize_t i = 0; i < got; ++i) {
                const uint8_t b = chunk[static_cast<size_t>(i)];
                if (b != 0) {
                    if (used < wire.size()) {
                        wire[used++] = b;
                    }
                    continue;
                }
                const size_t n = (used == 0) ? 0 : link::cobsDecode(wire.data(), used, raw.data(), raw.size());
                used = 0;
                link::Frame f;
                if ((n == 0) || (link::decodeRaw(raw.data(), n, f) != link::DecodeStatus::Ok)) {
                    ++bad;
                    continue;
                }
                if (f.unit == sim::kUnitRemote) {
                    remote.heard(f, atUs);
                    sim::DriveCommand command;
                    if (relay.relay(f, command)) {
                        command.errorCode = sim::kErrorNone;
                        link::Frame out = sim::driveCommandFrame(command);
                        out.counter = commandCounter++;
                        out.timestampMs = static_cast<uint32_t>((nowUs() - startUs) / 1000U);
                        std::array<uint8_t, link::kMaxRawSize> r{};
                        std::array<uint8_t, link::kMaxWireSize> w{};
                        const size_t rn = link::encodeRaw(out, r.data(), r.size());
                        const size_t wn = link::wrapWire(r.data(), rn, w.data(), w.size());
                        const uint64_t before = nowUs();
                        const bool ok = (wn != 0) && (write(fd, w.data(), wn) == static_cast<ssize_t>(wn));
                        const uint64_t after = nowUs();
                        (ok ? written : writeFailed) += 1U;
                        (ok ? totalWritten : totalWriteFailed) += 1U;
                        worstWriteUs = ((after - before) > worstWriteUs) ? (after - before) : worstWriteUs;
                        worstTurnUs = ((after - atUs) > worstTurnUs) ? (after - atUs) : worstTurnUs;
                        totalWorstWriteUs = ((after - before) > totalWorstWriteUs) ? (after - before) : totalWorstWriteUs;
                        totalWorstTurnUs = ((after - atUs) > totalWorstTurnUs) ? (after - atUs) : totalWorstTurnUs;
                        if (command.steeringPct != lastSteering) {
                            lastSteering = command.steeringPct;
                            waitingRoundTrip = true;
                            roundTripFromUs = atUs;
                            roundTripTarget = sim::frontRadians(command.steeringPct);
                        }
                    }
                } else if (f.unit == sim::kUnitVehicle) {
                    truck.heard(f, atUs);
                    // the motion part (payload byte 12): validity, 3 accelerations, 3 rates, roll, pitch, then the front angle applied in 0.1 degree (i16)
                    if (waitingRoundTrip && (f.length >= 31U) && ((f.payload[0] & 0x02U) != 0U) && ((f.payload[12] & 0x04U) != 0U)) {
                        const int16_t deci = static_cast<int16_t>(link::getLe16(&f.payload[12 + 1 + 16]));
                        const float applied = static_cast<float>(deci) / 10.0F * 3.14159265F / 180.0F;
                        if (std::fabs(applied - roundTripTarget) < 0.01F) {
                            const uint64_t rt = atUs - roundTripFromUs;
                            ++roundTrips;
                            sumRoundTripUs += rt;
                            worstRoundTripUs = (rt > worstRoundTripUs) ? rt : worstRoundTripUs;
                            waitingRoundTrip = false;
                        }
                    }
                } else if (f.unit == 0U) {
                    gateway.heard(f, atUs);
                    if (f.length >= 48U) {
                        gsFromPi = link::getLe32(&f.payload[12]);
                        gsToRadio = link::getLe32(&f.payload[16]);
                        gsDropped = link::getLe32(&f.payload[20]);
                        gsPiMissing = link::getLe32(&f.payload[36]);
                        gsLongestWait = link::getLe32(&f.payload[40]);
                        gsPiLongGaps = link::getLe32(&f.payload[44]);
                    }
                }
            }
        }
        const uint64_t t = nowUs();
        if (t >= nextPrintUs) {
            std::printf("t %4.0f", static_cast<double>(t - startUs) / 1e6);
            remote.print("remote");
            truck.print("truck");
            std::printf("  | cmd %u (fail %u), write %4.1f ms, turn %4.1f ms  | gw: from pi %u, to air %u, dropped %u, pi missing %u, wait %u ms, waits>100 %u  | bad %u\n",
                        written, writeFailed, static_cast<double>(worstWriteUs) / 1000.0, static_cast<double>(worstTurnUs) / 1000.0, gsFromPi, gsToRadio, gsDropped,
                        gsPiMissing, gsLongestWait, gsPiLongGaps, bad);
            std::fflush(stdout);
            remote.window();
            truck.window();
            gateway.window();
            written = writeFailed = 0;
            worstWriteUs = worstTurnUs = 0;
            nextPrintUs += 1000000U;
        }
    }
    const double s = static_cast<double>(seconds);
    std::printf("TOTAL %d s: remote %u fr (%.1f/s), missing %u (%.2f %%), longest gap %.0f ms, gaps>500 %u, worst extra %lld ms\n", seconds, remote.totalFrames,
                remote.totalFrames / s, remote.totalMissing, 100.0 * remote.totalMissing / (remote.totalFrames + remote.totalMissing + 1e-9),
                static_cast<double>(remote.totalWorstGapUs) / 1000.0, remote.gapsOver500, static_cast<long long>(remote.totalWorstExtraMs));
    std::printf("TOTAL %d s: truck  %u fr (%.1f/s), missing %u (%.2f %%), longest gap %.0f ms, gaps>500 %u, worst extra %lld ms\n", seconds, truck.totalFrames,
                truck.totalFrames / s, truck.totalMissing, 100.0 * truck.totalMissing / (truck.totalFrames + truck.totalMissing + 1e-9),
                static_cast<double>(truck.totalWorstGapUs) / 1000.0, truck.gapsOver500, static_cast<long long>(truck.totalWorstExtraMs));
    std::printf("TOTAL %d s: commands written %u, failed %u, longest write %.1f ms, longest remote->command %.1f ms; round trips (steering change -> truck applied) %u, "
                "mean %.0f ms, worst %.0f ms; undecodable %u\n",
                seconds, totalWritten, totalWriteFailed, static_cast<double>(totalWorstWriteUs) / 1000.0, static_cast<double>(totalWorstTurnUs) / 1000.0, roundTrips,
                roundTrips ? static_cast<double>(sumRoundTripUs) / roundTrips / 1000.0 : 0.0, static_cast<double>(worstRoundTripUs) / 1000.0, bad);
    std::printf("TOTAL gateway status at the end: from pi %u, new sent on the air %u, dropped %u, pi missing %u, waits>100 ms %u\n", gsFromPi, gsToRadio, gsDropped,
                gsPiMissing, gsPiLongGaps);
    close(fd);
    return 0;
}
