#include "live_source.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdio>
#include <ctime>

namespace sdv::host {

namespace {

using sdv::cluster::ClusterState;
using sdv::core::DriveState;
using sdv::core::LightsReport;
using sdv::core::RemoteDemands;
using sdv::core::VehicleState;

constexpr uint8_t kLightLeftBlinker = 0x01;
constexpr uint8_t kLightRightBlinker = 0x02;
constexpr uint8_t kLightLowBeam = 0x04;
constexpr uint8_t kLightHighBeam = 0x08;
constexpr uint8_t kLightBrake = 0x10;
constexpr uint8_t kLightHazard = 0x20;
constexpr uint64_t kCruiseNoteMs = 3000U;   // an end or a refusal of cruise control is told this long
constexpr uint8_t kWarnAbs = 0x01;
constexpr uint8_t kWarnObstacle = 0x02;
constexpr uint8_t kWarnFault = 0x04;

uint64_t monotonicMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

bool fresh(bool haveState, uint64_t publishedAtMs, uint64_t nowMs) noexcept
{
    return haveState && (nowMs >= publishedAtMs) && (static_cast<double>(nowMs - publishedAtMs) <= kStaleAfterMs);
}

sdv::cluster::Telltale telltale(Lamp lamp) noexcept
{
    switch (lamp) {
        case Lamp::AboutToBrake:
        case Lamp::Acting:
            return sdv::cluster::Telltale::Acting;
        case Lamp::Failed:
            return sdv::cluster::Telltale::Unavailable;
        case Lamp::Off:
            break;
    }
    return sdv::cluster::Telltale::Quiet;
}

/* Cruise control on the cluster: the set speed while it is on, what it is doing, and for a moment that it ended or was refused. */
void showCruise(const sdv::core::Region& region, uint64_t nowMs, ClusterState& s) noexcept
{
    sdv::core::CruiseReport cruise;
    uint64_t atMs = 0U;
    const bool have = sdv::core::readConsistent(region.cruise, cruise, atMs);
    s.cruiseNote = "";
    if (!fresh(have, atMs, nowMs)) {
        s.cruiseKmh = 0;
        return;
    }
    if (cruise.events != s.cruiseEvents) {
        s.cruiseRefused = (cruise.active == 0U) && (s.cruiseKmh == 0);   // it was off before: a request that was not granted
        s.cruiseEvents = cruise.events;
        s.cruiseNoteUntilMs = nowMs + kCruiseNoteMs;
    }
    s.cruiseKmh = (cruise.active != 0U) ? static_cast<int>(cruise.setKmh) : 0;
    if (nowMs < s.cruiseNoteUntilMs) {
        s.cruiseNote = (cruise.active != 0U) ? "SPEED NOT TAKEN" : (s.cruiseRefused ? "CRUISE NOT SET" : "CRUISE OFF");
    } else if ((cruise.flags & sdv::core::kCruiseCharging) != 0U) {
        s.cruiseNote = "CHARGING";
    } else if ((cruise.flags & sdv::core::kCruiseFollowing) != 0U) {
        s.cruiseNote = "FOLLOWING";
    } else if ((cruise.flags & sdv::core::kCruiseClimbing) != 0U) {
        s.cruiseNote = "ECO CLIMB";
    } else {
        // holding: nothing to add
    }
}

}  // namespace

ClusterState toClusterState(const sdv::core::Region& region, uint64_t nowMs, double dtS, const ClusterState& previous, DriverWarnings& warnings,
                            std::string& messageStorage, bool infotainmentOff)
{
    VehicleState vehicle;
    DriveState drive;
    RemoteDemands remote;
    uint64_t vehicleAtMs = 0U;
    uint64_t driveAtMs = 0U;
    uint64_t remoteAtMs = 0U;
    const bool haveVehicle = sdv::core::readConsistent(region.vehicle, vehicle, vehicleAtMs);
    const bool haveDrive = sdv::core::readConsistent(region.drive, drive, driveAtMs);
    const bool haveRemote = sdv::core::readConsistent(region.remote, remote, remoteAtMs);
    const bool vehicleFresh = fresh(haveVehicle, vehicleAtMs, nowMs);
    const bool driveFresh = fresh(haveDrive, driveAtMs, nowMs);
    const bool remoteFresh = fresh(haveRemote, remoteAtMs, nowMs);

    ClusterState s = previous;
    s.liveData = true;
    s.linkOk = vehicleFresh && driveFresh;
    ++s.frame;
    const Warnings told = warnings.step(readWarningInput(region, nowMs), nowMs);
    s.emergencyBraking = telltale(told.emergency);
    s.stability = telltale(told.stability);
    s.emergencyLit = emergencyLampLit(told.emergency, nowMs);
    s.stabilityLit = stabilityLampLit(told.stability, nowMs);
    showCruise(region, nowMs, s);
    if (!s.linkOk) {   // stale or missing: show that, do not keep drawing the last values as current
        s.speedKmh = 0.0;
        s.rpm = 0.0;
        s.brakeOn = s.absOn = s.obstacleOn = s.lowBeamOn = s.highBeamOn = s.turnLeft = s.turnRight = false;
        messageStorage = "NO LINK";
        s.message = messageStorage.c_str();
        return s;
    }
    sdv::core::SpeedReport averaged;   // the core's speed averaged over two turns of the speed sensor (speed_filter.hpp); the reading itself without it
    uint64_t averagedAtMs = 0U;
    const bool haveAveraged = sdv::core::readConsistent(region.speed, averaged, averagedAtMs) && fresh(true, averagedAtMs, nowMs) && (averaged.windowMs != 0U);
    s.speedKmh = static_cast<double>(haveAveraged ? averaged.speedMmPerS : vehicle.speedMmPerS) * 3.6 / 1000.0;
    s.tripKm += (s.speedKmh / 3600.0) * dtS;
    s.rpm = static_cast<double>(drive.motorRpm);
    s.batteryPct = static_cast<double>(drive.batteryPct);
    s.rangeKm = s.batteryPct * 3.8;
    s.gear = static_cast<char>(drive.gear);
    LightsReport commanded;   // what the core's last command asked for: the vehicle reports no lights of its own (vehicle_state.hpp)
    uint64_t commandedAtMs = 0U;
    const bool haveCommanded = sdv::core::readConsistent(region.lights, commanded, commandedAtMs);
    const uint8_t lights = static_cast<uint8_t>(drive.lights | (fresh(haveCommanded, commandedAtMs, nowMs) ? commanded.lights : 0U));
    s.lowBeamOn = (lights & kLightLowBeam) != 0U;
    s.highBeamOn = (lights & kLightHighBeam) != 0U;
    s.brakeOn = (lights & kLightBrake) != 0U;
    const bool hazard = (lights & kLightHazard) != 0U;
    const bool blinkNow = ((nowMs / 400U) % 2U) == 0U;
    s.turnLeft = blinkNow && (hazard || ((lights & kLightLeftBlinker) != 0U));   // an indicator blinks as the hazard lights do
    s.turnRight = blinkNow && (hazard || ((lights & kLightRightBlinker) != 0U));
    s.absOn = (drive.warnings & kWarnAbs) != 0U;
    s.obstacleOn = (drive.warnings & kWarnObstacle) != 0U;
    s.faultOn = (drive.warnings & kWarnFault) != 0U;
    s.batteryWarn = (drive.warnings & kVehicleBatteryLow) != 0U;

    if (told.emergency == Lamp::Acting) {
        messageStorage = "AEB BRAKING";
    } else if (s.obstacleOn) {
        messageStorage = "OBSTACLE AHEAD";
    } else if (s.brakeOn) {
        messageStorage = "BRAKING";
    } else if (s.stability == sdv::cluster::Telltale::Acting) {
        messageStorage = "STABILITY ACT";
    } else if ((drive.warnings & kVehicleNoDrive) != 0U) {
        messageStorage = "BATTERY EMPTY";
    } else if ((drive.warnings & kVehiclePowerLimited) != 0U) {
        messageStorage = "POWER LIMITED";
    } else if (s.faultOn) {
        messageStorage = "CHECK SYSTEM";
    } else if (s.emergencyBraking == sdv::cluster::Telltale::Unavailable) {
        messageStorage = "AEB OFF";
    } else if (s.stability == sdv::cluster::Telltale::Unavailable) {
        messageStorage = "ESC OFF";
    } else if (infotainmentOff) {
        messageStorage = "INFOTAINM. OFF";
    } else if (remoteFresh && ((remote.throttlePct > 0U) || (remote.brakePct > 0U))) {   // what the driver asks for, from the remote: two lines
        char text[32];
        if (remote.brakePct > 0U) {
            std::snprintf(text, sizeof(text), "BRAKE %u %%\nSTEER %+d %%", static_cast<unsigned>(remote.brakePct), static_cast<int>(remote.steeringPct));
        } else {
            std::snprintf(text, sizeof(text), "THR %u %%\nSTEER %+d %%", static_cast<unsigned>(remote.throttlePct), static_cast<int>(remote.steeringPct));
        }
        messageStorage = text;
    } else if (s.speedKmh < 2.0) {
        messageStorage = "READY";
    } else {
        messageStorage = "DRIVING";
    }
    s.message = messageStorage.c_str();
    return s;
}

LiveSource::~LiveSource()
{
    if (region_ != nullptr) {
        munmap(const_cast<sdv::core::Region*>(region_), sizeof(sdv::core::Region));
    }
}

bool LiveSource::attach()
{
    const int fd = shm_open(sdv::core::kRegionName, O_RDONLY, 0);
    if (fd < 0) {
        return false;
    }
    struct stat info{};
    if ((fstat(fd, &info) != 0) || (info.st_size < static_cast<off_t>(sizeof(sdv::core::Region)))) {   // not yet sized: reading it would fault
        close(fd);
        return false;
    }
    void* const mapped = mmap(nullptr, sizeof(sdv::core::Region), PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (mapped == MAP_FAILED) {
        return false;
    }
    const sdv::core::Region* const region = static_cast<const sdv::core::Region*>(mapped);
    if (!sdv::core::looksValid(*region)) {
        munmap(mapped, sizeof(sdv::core::Region));
        return false;
    }
    region_ = region;
    return true;
}

bool LiveSource::infotainmentOff()
{
    if (guardian_ == nullptr) {
        const int fd = shm_open(sdv::guardian::kStateName, O_RDONLY, 0);
        if (fd < 0) {
            return false;
        }
        struct stat info{};
        void* mapped = MAP_FAILED;
        if ((fstat(fd, &info) == 0) && (info.st_size >= static_cast<off_t>(sizeof(sdv::guardian::State)))) {
            mapped = mmap(nullptr, sizeof(sdv::guardian::State), PROT_READ, MAP_SHARED, fd, 0);
        }
        close(fd);
        if (mapped == MAP_FAILED) {
            return false;
        }
        guardian_ = static_cast<const sdv::guardian::State*>(mapped);
    }
    return (guardian_->magic.load(std::memory_order_acquire) == sdv::guardian::kStateMagic) && (guardian_->off.load(std::memory_order_relaxed) != 0U);
}

sdv::cluster::ClusterState LiveSource::update(double dtS, double socTempC)
{
    const uint64_t nowMs = monotonicMs();
    if ((region_ == nullptr) && (nowMs >= nextAttachMs_)) {
        nextAttachMs_ = nowMs + kAttachRetryMs;
        if (attach()) {
            std::fprintf(stderr, "live source: reading the region %s\n", sdv::core::kRegionName);
        } else if (!waitingReported_) {
            waitingReported_ = true;
            std::fprintf(stderr, "live source: waiting for the region %s of the safety core\n", sdv::core::kRegionName);
        }
    }
    if (region_ != nullptr) {
        state_ = toClusterState(*region_, nowMs, dtS, state_, warnings_, message_, infotainmentOff());
    } else {
        state_.liveData = true;
        state_.linkOk = false;
        state_.gear = 'P';
        state_.message = "NO LINK";
    }
    state_.socTempC = socTempC;
    startedMs_ = (startedMs_ == 0U) ? nowMs : startedMs_;
    state_.lampCheck = (nowMs - startedMs_) < kLampCheckMs;
    return state_;
}

}  // namespace sdv::host
