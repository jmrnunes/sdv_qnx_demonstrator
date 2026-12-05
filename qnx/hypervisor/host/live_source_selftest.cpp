/* Native test of the cluster's live data mapping (live_source.hpp). Prints PASS or FAIL for each check and exits 1 on any failure. */
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cstdint>
#include <cstring>
#include <ctime>
#include <iostream>
#include <new>
#include <string>

#include "../ui/guest/vehicle_reader.hpp"
#include "guest_view.hpp"
#include "live_source.hpp"

using namespace sdv::core;
using sdv::cluster::ClusterState;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    if (!ok) {
        ++failures;
    }
}

bool near(double a, double b) { return (a - b) < 0.01 && (b - a) < 0.01; }

Region& filled(uint64_t atMs, uint8_t lights, uint8_t warnings, uint16_t speedMmPerS, uint8_t throttle = 0, uint8_t brake = 0)
{
    static Region region;
    new (&region) Region();   // a fresh region each time (it holds atomics and cannot be assigned)
    initialise(region);
    VehicleState v;
    v.speedMmPerS = speedMmPerS;
    publish(region.vehicle, v, atMs);
    DriveState d;
    d.gear = 'D';
    d.motorRpm = 3000;
    d.batteryPct = 80;
    d.lights = lights;
    d.warnings = warnings;
    publish(region.drive, d, atMs);
    RemoteDemands r;
    r.throttlePct = throttle;
    r.brakePct = brake;
    r.steeringPct = -20;
    publish(region.remote, r, atMs);
    return region;
}

/* The telltales' rules without a history, for a single reading of a region. */
sdv::host::DriverWarnings& freshRules()
{
    static sdv::host::DriverWarnings rules;
    rules = sdv::host::DriverWarnings{};
    return rules;
}

/* The guardian's switching off is told to the driver, below the safety messages. */
void testInfotainmentOff()
{
    std::string message;
    const ClusterState off = sdv::host::toClusterState(filled(1000U, 0U, 0U, 0U), 1010U, 0.1, ClusterState{}, freshRules(), message, true);
    check(std::string(off.message) == "INFOTAINM. OFF", "infotainment switched off: the cluster says so");
    check(off.liveData && !ClusterState{}.liveData, "a state read from the core is marked as live data, so that the footer does not call it random");
    std::string other;
    const ClusterState braking = sdv::host::toClusterState(filled(1000U, 0x10U, 0U, 0U), 1010U, 0.1, ClusterState{}, freshRules(), other, true);
    check(std::string(braking.message) == "BRAKING", "infotainment switched off: braking is still shown first");
}

/* The safety functions on the cluster, from what the core says it did. */
void testTelltales()
{
    using sdv::cluster::Telltale;
    const auto shown = [](const AssistReport& report, uint64_t atMs, uint64_t nowMs) {
        Region& region = filled(nowMs - 10U, 0U, 0U, 5000U);
        publish(region.assist, report, atMs);
        static std::string message;
        return sdv::host::toClusterState(region, nowMs, 0.1, ClusterState{}, freshRules(), message);
    };
    AssistReport braking;
    braking.emergencyBraking = 1U;
    ClusterState s = shown(braking, 5000U, 5010U);
    check((s.emergencyBraking == Telltale::Acting) && (s.stability == Telltale::Quiet) && (std::string(s.message) == "AEB BRAKING"), "emergency braking: its telltale and message");
    AssistReport sliding;
    sliding.stabilityActing = 1U;
    s = shown(sliding, 5000U, 5010U);
    check((s.stability == Telltale::Acting) && (std::string(s.message) == "STABILITY ACT"), "the stability control acting: its telltale and message");
    AssistReport blind;
    blind.emergencyUnavailable = 1U;
    blind.stabilityUnavailable = 1U;
    s = shown(blind, 5000U, 5010U);
    check((s.emergencyBraking == Telltale::Unavailable) && (s.stability == Telltale::Unavailable) && (std::string(s.message) == "AEB OFF"),
          "functions that cannot act are shown as such");
    AssistReport coming;
    coming.emergencyWarning = 1U;
    s = shown(coming, 5000U, 5010U);
    check((s.emergencyBraking == Telltale::Acting) && s.emergencyLit && (std::string(s.message) != "AEB BRAKING"), "about to brake: the emergency braking telltale blinks, lit first, with no braking message");
    s = shown(coming, 5500U, 5510U);
    check((s.emergencyBraking == Telltale::Acting) && !s.emergencyLit, "about to brake: dark in the second half of its second");
    s = shown(braking, 1000U, 5010U);
    check(s.emergencyBraking == Telltale::Quiet, "an old report of the core lights nothing");
}

/* The vehicle's low pack on the cluster. */
void testBattery()
{
    std::string message;
    const auto shown = [&message](uint8_t warnings, uint8_t lights) {
        return sdv::host::toClusterState(filled(1000U, lights, warnings, 5000U), 1010U, 0.1, ClusterState{}, freshRules(), message);
    };
    ClusterState s = shown(0x08U, 0U);
    check(s.batteryWarn && (std::string(s.message) == "DRIVING"), "a low pack: the battery telltale");
    s = shown(0x18U, 0U);
    check(s.batteryWarn && (std::string(s.message) == "POWER LIMITED"), "a limited vehicle says so");
    s = shown(0x28U, 0x10U);
    check(s.batteryWarn && (std::string(s.message) == "BRAKING"), "no motor drive: braking is still shown first");
    s = shown(0x28U, 0U);
    check(std::string(s.message) == "BATTERY EMPTY", "no motor drive: said otherwise");
}

/* What Linux is given of the vehicle. */
void testGuestView()
{
    Region& region = filled(1000U, 0U, 0U, 0U);
    MotionState motion;
    motion.validity = kMotionAccelValid;
    motion.accelCmPerS2 = {150, -80, 0};
    motion.pitchDeciDeg = 25;
    motion.rollDeciDeg = -40;
    publish(region.motion, motion, 1000U);
    shm_vehicle view{};
    sdv::host::updateGuestView(&region, 1100U, view);
    check((view.valid == 1U) && (view.accel_x_cm_s2 == 150) && (view.accel_y_cm_s2 == -80) && (view.pitch_deci_deg == 25) && (view.roll_deci_deg == -40) &&
              ((view.sequence & 1U) == 0U) && (view.beat == 1U),
          "guest view: current motion data is copied, as one whole update");
    sdv::host::updateGuestView(&region, 1000U + sdv::host::kViewStaleMs + 1U, view);
    check((view.valid == 0U) && (view.accel_x_cm_s2 == 0) && (view.beat == 2U), "guest view: old data is not passed on");
    view.sequence = 7U;   // left odd by a writer that was ended halfway
    sdv::host::updateGuestView(nullptr, 1100U, view);
    check((view.valid == 0U) && ((view.sequence & 1U) == 0U), "guest view: without the core nothing is current, and the number is even again");
}

/* Both ends of the way to the screen: what the host writes is what the guest's attitude screen is given. */
void testVehicleReader()
{
    using sdv::ui::AttitudeData;
    using sdv::ui::AttitudeSource;
    Region& region = filled(1000U, 0U, 0U, 0U);
    MotionState motion;
    motion.validity = kMotionAccelValid;
    motion.accelCmPerS2 = {98, 196, 0};
    motion.pitchDeciDeg = 30;
    motion.rollDeciDeg = -50;
    publish(region.motion, motion, 1000U);
    shm_vehicle view{};
    sdv::ui::VehicleReader reader(view);
    check((view.magic == SHM_VEHICLE_MAGIC) && (reader.read(0.0).source == AttitudeSource::NoData), "reader: it marks its region ready, and has no data before the host writes");
    sdv::host::updateGuestView(&region, 1010U, view);
    const AttitudeData a = reader.read(0.1);
    check((a.source == AttitudeSource::Vehicle) && near(a.pitch, 3.0) && near(a.roll, -5.0) && near(a.longitudinal, 0.1) && near(a.lateral, -0.2),
          "reader: degrees and g, the acceleration to the left shown as negative sideways");
    check(reader.read(0.1 + sdv::ui::VehicleReader::kSilentS - 0.05).source == AttitudeSource::Vehicle, "reader: a short pause of the host is bridged");
    check(reader.read(0.2 + sdv::ui::VehicleReader::kSilentS).source == AttitudeSource::NoData, "reader: a host that stops writing leaves no data on the screen");
    sdv::host::updateGuestView(nullptr, 1020U, view);
    check(reader.read(2.0).source == AttitudeSource::NoData, "reader: the host saying there is nothing current shows no data");
}

/* The reader and a region that is not there yet, on the real shared memory of the machine that runs the test. */
void testAttach()
{
    shm_unlink(kRegionName);
    sdv::host::LiveSource source;
    ClusterState s = source.update(0.1, 40.0);
    check(!s.linkOk && (std::string(s.message) == "NO LINK") && near(s.socTempC, 40.0), "no region yet: NO LINK, and the cluster keeps running");

    const int fd = shm_open(kRegionName, O_RDWR | O_CREAT, 0600);
    const timespec pause{0, static_cast<long>(sdv::host::kAttachRetryMs + 100U) * 1000L * 1000L};
    nanosleep(&pause, nullptr);
    s = source.update(0.1, 40.0);
    check((fd >= 0) && !s.linkOk, "a region that is not sized yet is not read");

    bool ready = (fd >= 0) && (ftruncate(fd, static_cast<off_t>(sizeof(Region))) == 0);
    void* const mapped = ready ? mmap(nullptr, sizeof(Region), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
    ready = mapped != MAP_FAILED;
    if (ready) {
        Region* const region = new (mapped) Region();
        initialise(*region);
        timespec now{};
        clock_gettime(CLOCK_MONOTONIC, &now);
        const uint64_t nowMs = (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
        VehicleState vehicle;
        vehicle.speedMmPerS = 1000;
        publish(region->vehicle, vehicle, nowMs + sdv::host::kAttachRetryMs);
        DriveState drive;
        drive.gear = 'D';
        publish(region->drive, drive, nowMs + sdv::host::kAttachRetryMs);
        nanosleep(&pause, nullptr);
        s = source.update(0.1, 40.0);
    }
    check(ready && s.linkOk && near(s.speedKmh, 3.6) && (s.gear == 'D'), "the region appears later: the reader maps it and shows its data");
    if (ready) {
        munmap(mapped, sizeof(Region));
    }
    if (fd >= 0) {
        close(fd);
    }
    shm_unlink(kRegionName);
}

}  // namespace

int main()
{
    std::string text;
    const ClusterState none{};

    {
        const Region& region = filled(10000, 0x04 | 0x01, 0, 1000);
        const ClusterState s = sdv::host::toClusterState(region, 10100, 0.1, none, freshRules(), text);
        check(s.linkOk && near(s.speedKmh, 3.6) && near(s.rpm, 3000.0) && near(s.batteryPct, 80.0) && (s.gear == 'D'),
              "fresh data: 1000 mm/s, full-size, is 3.6 km/h on the cluster; rpm, battery and gear are copied");
        check(s.lowBeamOn && !s.highBeamOn && s.turnLeft && !s.turnRight && !s.brakeOn, "fresh data: the light bits map to the icons");
        check(std::string(s.message) == "DRIVING", "fresh data: moving, no warning: DRIVING");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x10, 0x02, 1000), 10100, 0.1, none, freshRules(), text);
        check(s.obstacleOn && s.brakeOn && std::string(s.message) == "OBSTACLE AHEAD", "the obstacle warning has the highest message priority");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x00, 0x04, 1000), 10100, 0.1, none, freshRules(), text);
        check(s.faultOn && std::string(s.message) == "CHECK SYSTEM", "a fault shows CHECK SYSTEM");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x00, 0x00, 1000, 42, 0), 10100, 0.1, none, freshRules(), text);
        check(std::string(s.message) == "T42 B0 S-20", "the driver's demands from the remote are shown when nothing more urgent is");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x00, 0x00, 0), 10100, 0.1, none, freshRules(), text);
        check(std::string(s.message) == "READY", "stopped, no warning: READY");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x20, 0x00, 500), 10000, 0.1, none, freshRules(), text);
        const ClusterState t = sdv::host::toClusterState(filled(10000, 0x20, 0x00, 500), 10400, 0.1, none, freshRules(), text);
        check(!s.turnLeft && !s.turnRight && t.turnLeft && t.turnRight, "hazard lights blink both indicators together (off at 10000 ms, on at 10400 ms: the phase is the host clock / 400 ms)");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x04, 0x00, 1000), 11500, 0.1, none, freshRules(), text);
        check(!s.linkOk && near(s.speedKmh, 0.0) && !s.lowBeamOn && (std::string(s.message) == "NO LINK"), "data older than a second is stale: no link, zero speed, NO LINK");
    }
    {
        Region empty;
        initialise(empty);
        const ClusterState s = sdv::host::toClusterState(empty, 10000, 0.1, none, freshRules(), text);
        check(!s.linkOk && (std::string(s.message) == "NO LINK"), "nothing published yet: no link");
    }
    {
        ClusterState previous{};
        previous.tripKm = 1.0;
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0, 0, 1000), 10100, 3600.0, previous, freshRules(), text);
        check(near(s.tripKm, 1.0 + 3.6), "the trip distance accumulates: 3.6 km/h for an hour adds 3.6 km");
    }
    testInfotainmentOff();
    testTelltales();
    testBattery();
    testGuestView();
    testVehicleReader();
    testAttach();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
