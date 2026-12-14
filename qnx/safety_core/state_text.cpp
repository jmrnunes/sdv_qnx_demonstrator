/* The vehicle state region as text (state_text.hpp). The lines are those state_dump has always printed. */
#include "state_text.hpp"

#include <cstdarg>
#include <cstdio>

namespace sdv::core {

namespace {

/* Appends formatted text to a fixed buffer; what does not fit is dropped, and the buffer stays ended with a 0. */
class Text {
public:
    Text(char* out, std::size_t size) noexcept : out_(out), size_(size)
    {
        if (size_ != 0U) {
            out_[0] = '\0';
        }
    }

    __attribute__((format(printf, 2, 3))) void add(const char* format, ...) noexcept
    {
        if (used_ + 1U >= size_) {
            return;
        }
        va_list args;
        va_start(args, format);
        const int wrote = std::vsnprintf(out_ + used_, size_ - used_, format, args);
        va_end(args);
        if (wrote > 0) {
            const std::size_t room = size_ - used_ - 1U;
            used_ += (static_cast<std::size_t>(wrote) < room) ? static_cast<std::size_t>(wrote) : room;
        }
    }

    std::size_t used() const noexcept { return used_; }

private:
    char* out_;
    std::size_t size_;
    std::size_t used_ = 0U;
};

}  // namespace

std::size_t formatState(const Region& region, uint64_t nowMs, char* out, std::size_t size) noexcept
{
    Text text(out, size);
    VehicleState vehicle;
    DriveState drive;
    RemoteDemands remote;
    GatewayStatus gateway;
    uint64_t driveAtMs = 0U;
    uint64_t remoteAtMs = 0U;
    uint64_t vehicleAtMs = 0U;
    uint64_t gatewayAtMs = 0U;
    if (readConsistent(region.vehicle, vehicle, vehicleAtMs)) {
        text.add("vehicle  counter %10u  sender t %10u ms  corners %u %u %u %u mm  speed %u mm/s  flags %02X  age %llu ms\n", vehicle.counter, vehicle.timestampMs,
                 vehicle.cornerMm[0], vehicle.cornerMm[1], vehicle.cornerMm[2], vehicle.cornerMm[3], vehicle.speedMmPerS, vehicle.flags,
                 static_cast<unsigned long long>(nowMs - vehicleAtMs));
    } else {
        text.add("vehicle  no state yet\n");
    }
    if (readConsistent(region.drive, drive, driveAtMs)) {
        text.add("drive    counter %10u  gear %c  motor %u rpm  battery %u %%  motor %u C  lights %02X  warnings %02X  age %llu ms\n", drive.counter,
                 static_cast<char>(drive.gear), drive.motorRpm, drive.batteryPct, drive.motorTempC, drive.lights, drive.warnings,
                 static_cast<unsigned long long>(nowMs - driveAtMs));
    } else {
        text.add("drive    no state yet\n");
    }
    if (readConsistent(region.remote, remote, remoteAtMs)) {
        text.add("remote   counter %10u  throttle %u %%  brake %u %%  steering %d %%  trim %d %%  gear request %c  buttons %02X  age %llu ms\n", remote.counter,
                 remote.throttlePct, remote.brakePct, static_cast<int>(remote.steeringPct), static_cast<int>(remote.trimPct), static_cast<char>(remote.gearRequest),
                 remote.buttons, static_cast<unsigned long long>(nowMs - remoteAtMs));
    } else {
        text.add("remote   no state yet\n");
    }
    if (readConsistent(region.gateway, gateway, gatewayAtMs)) {
        text.add("gateway  counter %10u  sender t %10u ms  queued %u  dropped (queue full) %u  dropped (USB full) %u  from the core %u, sent on %u, dropped %u, last %d ms ago  failsafe sent %u, refused %u  core frames missing %u, longest wait %u ms, waits over 100 ms %u  age %llu ms\n",
                 gateway.counter, gateway.timestampMs, gateway.queued, gateway.droppedQueueFull, gateway.droppedUsbFull, gateway.framesFromPi, gateway.framesToRadio,
                 gateway.droppedFromPi, (gateway.msSinceFromPi == 0xFFFFFFFFU) ? -1 : static_cast<int>(gateway.msSinceFromPi), gateway.failsafeSent,
                 gateway.failsafeRefused, gateway.piMissing, gateway.piLongestGapMs, gateway.piLongGaps, static_cast<unsigned long long>(nowMs - gatewayAtMs));
    } else {
        text.add("gateway  no state yet\n");
    }
    AssistReport assist;
    CruiseReport cruise;
    uint64_t assistAtMs = 0U;
    uint64_t cruiseAtMs = 0U;
    if (readConsistent(region.assist, assist, assistAtMs) && readConsistent(region.cruise, cruise, cruiseAtMs)) {
        text.add("safety   braking %u (about to %u, unavailable %u)  stability acting %u (unavailable %u)  cruise active %u set %u aim %u km/h flags %02X  last end or refusal %u (count %u)\n",
                 assist.emergencyBraking, assist.emergencyWarning, assist.emergencyUnavailable, assist.stabilityActing, assist.stabilityUnavailable, cruise.active,
                 cruise.setKmh, cruise.targetKmh, cruise.flags, static_cast<unsigned>(cruise.why), cruise.events);
    } else {
        text.add("safety   no report yet\n");
    }
    LightsReport lights;
    uint64_t lightsAtMs = 0U;
    if (readConsistent(region.lights, lights, lightsAtMs)) {
        text.add("lights   commanded %02X (left 01, right 02, low 04, high 08, brake 10, hazard 20)\n", lights.lights);
    } else {
        text.add("lights   no report yet\n");
    }
    RearSteerReport rear;
    uint64_t rearAtMs = 0U;
    if (readConsistent(region.rear, rear, rearAtMs)) {
        const uint32_t aged = rear.requests - rear.unmatched;
        text.add("rear     requests %u, missing %u, without age %u, late %u  age last %u ms, mean %llu ms, max %u ms  asked %.1f deg, applied %.1f deg (%s)\n",
                 rear.requests, rear.gaps, rear.unmatched, rear.late, rear.ageLastMs,
                 static_cast<unsigned long long>((aged != 0U) ? (rear.ageSumMs / aged) : 0U), rear.ageMaxMs,
                 static_cast<double>(rear.requestedDeciDeg) / 10.0, static_cast<double>(rear.appliedDeciDeg) / 10.0, (rear.applying != 0U) ? "applying" : "not applying");
    } else {
        text.add("rear     no report yet\n");
    }
    SpeedReport speed;
    uint64_t speedAtMs = 0U;
    if (readConsistent(region.speed, speed, speedAtMs)) {
        text.add("speed    averaged %u mm/s (%.1f km/h) over %u ms\n", speed.speedMmPerS, static_cast<double>(speed.speedMmPerS) * 0.0036,
                 static_cast<unsigned>(speed.windowMs));
    } else {
        text.add("speed    no report yet\n");
    }
    text.add("core     accepted %llu, frames missing %llu, sender restarts %llu, commands sent %llu (failed %llu), command mode %u (0 normal, 1 remote stale, 2 vehicle stale)\n",
             static_cast<unsigned long long>(region.counters.accepted.load()), static_cast<unsigned long long>(region.counters.framesMissing.load()),
             static_cast<unsigned long long>(region.counters.senderRestarts.load()), static_cast<unsigned long long>(region.counters.commandsSent.load()),
             static_cast<unsigned long long>(region.counters.commandWriteFailures.load()), static_cast<unsigned>(region.counters.commandMode.load()));
    return text.used();
}

}  // namespace sdv::core
