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
    check(ready && s.linkOk && near(s.speedKmh, 36.0) && (s.gear == 'D'), "the region appears later: the reader maps it and shows its data");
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
        const ClusterState s = sdv::host::toClusterState(region, 10100, 0.1, none, text);
        check(s.linkOk && near(s.speedKmh, 36.0) && near(s.rpm, 3000.0) && near(s.batteryPct, 80.0) && (s.gear == 'D'),
              "fresh data: 1000 mm/s on a 1:10 model is 36 km/h on the cluster; rpm, battery and gear are copied");
        check(s.lowBeamOn && !s.highBeamOn && s.turnLeft && !s.turnRight && !s.brakeOn, "fresh data: the light bits map to the icons");
        check(std::string(s.message) == "DRIVING", "fresh data: moving, no warning: DRIVING");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x10, 0x02, 1000), 10100, 0.1, none, text);
        check(s.obstacleOn && s.brakeOn && std::string(s.message) == "OBSTACLE AHEAD", "the obstacle warning has the highest message priority");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x00, 0x04, 1000), 10100, 0.1, none, text);
        check(s.faultOn && std::string(s.message) == "CHECK SYSTEM", "a fault shows CHECK SYSTEM");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x00, 0x00, 1000, 42, 0), 10100, 0.1, none, text);
        check(std::string(s.message) == "T42 B0 S-20", "the driver's demands from the remote are shown when nothing more urgent is");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x00, 0x00, 0), 10100, 0.1, none, text);
        check(std::string(s.message) == "READY", "stopped, no warning: READY");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x20, 0x00, 500), 10000, 0.1, none, text);
        const ClusterState t = sdv::host::toClusterState(filled(10000, 0x20, 0x00, 500), 10400, 0.1, none, text);
        check(!s.turnLeft && !s.turnRight && t.turnLeft && t.turnRight, "hazard lights blink both indicators together (off at 10000 ms, on at 10400 ms: the phase is the host clock / 400 ms)");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x04, 0x00, 1000), 11500, 0.1, none, text);
        check(!s.linkOk && near(s.speedKmh, 0.0) && !s.lowBeamOn && (std::string(s.message) == "NO LINK"), "data older than a second is stale: no link, zero speed, NO LINK");
    }
    {
        Region empty;
        initialise(empty);
        const ClusterState s = sdv::host::toClusterState(empty, 10000, 0.1, none, text);
        check(!s.linkOk && (std::string(s.message) == "NO LINK"), "nothing published yet: no link");
    }
    {
        ClusterState previous{};
        previous.tripKm = 1.0;
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0, 0, 1000), 10100, 3600.0, previous, text);
        check(near(s.tripKm, 1.0 + 36.0), "the trip distance accumulates: 36 km/h for an hour adds 36 km");
    }
    testAttach();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
