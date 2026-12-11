/* Prints the vehicle state region the safety core publishes, once a second (qnx/safety_core/README.md; C++17). A reader: it maps the region read-only
 * and never writes.   state_dump [count]     count lines, default 10 (0 = until stopped) */
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>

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
        sdv::core::VehicleState vehicle;
        sdv::core::DriveState drive;
        sdv::core::RemoteDemands remote;
        sdv::core::GatewayStatus gateway;
        uint64_t driveAtMs = 0U;
        uint64_t remoteAtMs = 0U;
        uint64_t vehicleAtMs = 0U;
        uint64_t gatewayAtMs = 0U;
        const uint64_t nowMs = monotonicMs();
        if (sdv::core::readConsistent(region.vehicle, vehicle, vehicleAtMs)) {
            std::printf("vehicle  counter %10u  sender t %10u ms  corners %u %u %u %u mm  speed %u mm/s  flags %02X  age %llu ms\n", vehicle.counter,
                        vehicle.timestampMs, vehicle.cornerMm[0], vehicle.cornerMm[1], vehicle.cornerMm[2], vehicle.cornerMm[3], vehicle.speedMmPerS, vehicle.flags,
                        static_cast<unsigned long long>(nowMs - vehicleAtMs));
        } else {
            std::printf("vehicle  no state yet\n");
        }
        if (sdv::core::readConsistent(region.drive, drive, driveAtMs)) {
            std::printf("drive    counter %10u  gear %c  motor %u rpm  battery %u %%  motor %u C  lights %02X  warnings %02X  age %llu ms\n", drive.counter,
                        static_cast<char>(drive.gear), drive.motorRpm, drive.batteryPct, drive.motorTempC, drive.lights, drive.warnings,
                        static_cast<unsigned long long>(nowMs - driveAtMs));
        } else {
            std::printf("drive    no state yet\n");
        }
        if (sdv::core::readConsistent(region.remote, remote, remoteAtMs)) {
            std::printf("remote   counter %10u  throttle %u %%  brake %u %%  steering %d %%  trim %d %%  gear request %c  buttons %02X  age %llu ms\n", remote.counter,
                        remote.throttlePct, remote.brakePct, static_cast<int>(remote.steeringPct), static_cast<int>(remote.trimPct), static_cast<char>(remote.gearRequest), remote.buttons,
                        static_cast<unsigned long long>(nowMs - remoteAtMs));
        } else {
            std::printf("remote   no state yet\n");
        }
        if (sdv::core::readConsistent(region.gateway, gateway, gatewayAtMs)) {
            std::printf("gateway  counter %10u  sender t %10u ms  queued %u  dropped (queue full) %u  dropped (USB full) %u  from the core %u, sent on %u, dropped %u, last %d ms ago  failsafe sent %u, refused %u  core frames missing %u, longest wait %u ms, waits over 100 ms %u  age %llu ms\n",
                        gateway.counter, gateway.timestampMs, gateway.queued, gateway.droppedQueueFull, gateway.droppedUsbFull, gateway.framesFromPi, gateway.framesToRadio,
                        gateway.droppedFromPi, (gateway.msSinceFromPi == 0xFFFFFFFFU) ? -1 : static_cast<int>(gateway.msSinceFromPi), gateway.failsafeSent, gateway.failsafeRefused, gateway.piMissing, gateway.piLongestGapMs, gateway.piLongGaps, static_cast<unsigned long long>(nowMs - gatewayAtMs));
        } else {
            std::printf("gateway  no state yet\n");
        }
        sdv::core::AssistReport assist;
        sdv::core::CruiseReport cruise;
        uint64_t assistAtMs = 0U;
        uint64_t cruiseAtMs = 0U;
        if (sdv::core::readConsistent(region.assist, assist, assistAtMs) && sdv::core::readConsistent(region.cruise, cruise, cruiseAtMs)) {
            std::printf("safety   braking %u (about to %u, unavailable %u)  stability acting %u (unavailable %u)  cruise active %u set %u aim %u km/h flags %02X  last end or refusal %u (count %u)\n",
                        assist.emergencyBraking, assist.emergencyWarning, assist.emergencyUnavailable, assist.stabilityActing, assist.stabilityUnavailable, cruise.active, cruise.setKmh,
                        cruise.targetKmh, cruise.flags, static_cast<unsigned>(cruise.why), cruise.events);
        } else {
            std::printf("safety   no report yet\n");
        }
        sdv::core::LightsReport lights;
        uint64_t lightsAtMs = 0U;
        if (sdv::core::readConsistent(region.lights, lights, lightsAtMs)) {
            std::printf("lights   commanded %02X (left 01, right 02, low 04, high 08, brake 10, hazard 20)\n", lights.lights);
        } else {
            std::printf("lights   no report yet\n");
        }
        sdv::core::RearSteerReport rear;
        uint64_t rearAtMs = 0U;
        if (sdv::core::readConsistent(region.rear, rear, rearAtMs)) {
            const uint32_t aged = rear.requests - rear.unmatched;
            std::printf("rear     requests %u, missing %u, without age %u, late %u  age last %u ms, mean %llu ms, max %u ms  asked %.1f deg, applied %.1f deg (%s)\n",
                        rear.requests, rear.gaps, rear.unmatched, rear.late, rear.ageLastMs,
                        static_cast<unsigned long long>((aged != 0U) ? (rear.ageSumMs / aged) : 0U), rear.ageMaxMs,
                        static_cast<double>(rear.requestedDeciDeg) / 10.0, static_cast<double>(rear.appliedDeciDeg) / 10.0, (rear.applying != 0U) ? "applying" : "not applying");
        } else {
            std::printf("rear     no report yet\n");
        }
        sdv::core::SpeedReport speed;
        uint64_t speedAtMs = 0U;
        if (sdv::core::readConsistent(region.speed, speed, speedAtMs)) {
            std::printf("speed    averaged %u mm/s (%.1f km/h) over %u ms\n", speed.speedMmPerS, static_cast<double>(speed.speedMmPerS) * 0.0036, static_cast<unsigned>(speed.windowMs));
        } else {
            std::printf("speed    no report yet\n");
        }
        std::printf("core     accepted %llu, frames missing %llu, sender restarts %llu, commands sent %llu (failed %llu), command mode %u (0 normal, 1 remote stale, 2 vehicle stale)\n",
                    static_cast<unsigned long long>(region.counters.accepted.load()), static_cast<unsigned long long>(region.counters.framesMissing.load()),
                    static_cast<unsigned long long>(region.counters.senderRestarts.load()), static_cast<unsigned long long>(region.counters.commandsSent.load()),
                    static_cast<unsigned long long>(region.counters.commandWriteFailures.load()), static_cast<unsigned>(region.counters.commandMode.load()));
        std::fflush(stdout);
        if ((count != 0) && (line + 1 >= count)) {
            break;
        }
        sleep(1);
    }
    return 0;
}
