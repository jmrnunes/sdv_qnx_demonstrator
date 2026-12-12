/* Native test of the cluster's live data mapping (live_source.hpp). Prints PASS or FAIL for each check and exits 1 on any failure. */
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <iostream>
#include <new>
#include <string>

#include "../ui/guest/cruise_app.hpp"
#include "../ui/guest/vehicle_reader.hpp"
#include "cruise_proposals.hpp"
#include "hazard_proposals.hpp"
#include "rear_proposals.hpp"
#include "../../safety_core/control_logic.hpp"
#include "../../safety_core/hazard_request.hpp"
#include "../../safety_core/rear_request.hpp"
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

/* Cruise control on the cluster, and what Linux is given of it and may propose. */
void testCruise()
{
    std::string message;
    Region& region = filled(1000U, 0U, 0U, 11111U);
    sdv::core::CruiseReport cruise;
    cruise.active = 1U;
    cruise.setKmh = 40U;
    cruise.targetKmh = 37U;
    cruise.flags = sdv::core::kCruiseFollowing;
    publish(region.cruise, cruise, 1000U);
    ClusterState s = sdv::host::toClusterState(region, 1010U, 0.1, ClusterState{}, freshRules(), message);
    check((s.cruiseKmh == 40) && (std::string(s.cruiseNote) == "FOLLOWING"), "cruise on the cluster: the set speed, and that it follows");
    cruise = sdv::core::CruiseReport{};
    cruise.why = sdv::core::CruiseEnd::DataLost;
    cruise.events = 1U;
    publish(region.cruise, cruise, 1020U);
    s = sdv::host::toClusterState(region, 1030U, 0.1, s, freshRules(), message);
    check((s.cruiseKmh == 0) && (std::string(s.cruiseNote) == "CRUISE OFF"), "cruise ended: the cluster says so");
    cruise.events = 2U;
    publish(region.cruise, cruise, 1040U);
    s = sdv::host::toClusterState(region, 1050U, 0.1, s, freshRules(), message);
    check(std::string(s.cruiseNote) == "CRUISE NOT SET", "cruise refused while off: said as not set");
    publish(region.cruise, cruise, 4100U);
    s = sdv::host::toClusterState(region, 4110U, 0.1, s, freshRules(), message);
    check(std::string(s.cruiseNote).empty(), "and only for a moment");

    static shm_vehicle view{};
    cruise.active = 1U;
    cruise.setKmh = 45U;
    Region& other = filled(1000U, 0U, 0U, 11111U);
    publish(other.cruise, cruise, 1000U);
    sdv::host::updateGuestView(&other, 1010U, view);
    sdv::ui::VehicleReader reader(view);
    sdv::host::updateGuestView(&other, 1020U, view);
    static_cast<void>(reader.read(1.0));
    check(reader.cruise().current && reader.cruise().active && (reader.cruise().speedKmh == 40U) && (reader.cruise().setKmh == 45U), "guest view: speed and cruise control reach the reader");

    sdv::ui::CruiseApp app;
    std::uint32_t word = 0U;
    app.setData(reader.cruise());
    app.tick(10.0, 0.03);
    static_cast<void>(app.touchDown(sdv::ui::CruiseApp::kArrowX + 10, sdv::ui::CruiseApp::kUpY + 10));
    static_cast<void>(app.touchDown(sdv::ui::CruiseApp::kArrowX + 10, sdv::ui::CruiseApp::kUpY + 10));
    app.tick(11.5, 0.03);
    const bool counting = (app.pendingKmh() == 55) && !app.takeProposal(word);
    app.tick(12.1, 0.03);
    check(counting && app.takeProposal(word) && (((word >> 8U) & 0xFFU) == SHM_CRUISE_SPEED) && ((word & 0xFFU) == 55U), "cruise view: the arrows count, and two seconds later the speed is proposed");
    for (int i = 0; i < 9; ++i) {
        static_cast<void>(app.touchDown(sdv::ui::CruiseApp::kArrowX + 10, sdv::ui::CruiseApp::kUpY + 10));
    }
    check(app.pendingKmh() == 60, "cruise view: never beyond the range");

    sdv::host::CruiseProposalFilter filter;
    std::uint32_t passed = 0U;
    const bool oldIgnored = !filter.take(word, 100U, passed);
    const bool taken = filter.take(word + 0x10000U, 200U, passed) && (((passed >> 8U) & 0xFFU) == SHM_CRUISE_SPEED) && ((passed & 0xFFU) == 55U);
    const bool tooSoon = !filter.take(word + 0x20000U, 250U, passed) && filter.take(word + 0x20000U, 450U, passed);
    check(oldIgnored && taken && tooSoon && !filter.take(0x00030900U, 900U, passed), "host: only a new, known proposal is passed on, at most five a second");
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

/* Rear steering, both ways: what the guest is given, and its request on the way to the safety core (rear_proposals.hpp, safety_core/rear_request.hpp). */
/* The front angle the guest is given is the one the core commands: the same steering with the trim as decide(), through the steering table. */
void testCommandedFront()
{
    static Region region;
    new (&region) Region();
    initialise(region);
    DecisionMemory memory;
    bool same = true;
    uint64_t nowMs = 1000U;
    for (int trim = -100; trim <= 100; trim += 25) {
        for (int steering = -100; steering <= 100; steering += 7) {
            RemoteDemands remote;
            remote.steeringPct = static_cast<int8_t>(steering);
            remote.trimPct = static_cast<int8_t>(trim);
            Decision decision;
            for (int n = 0; n < 50; ++n) {   // long enough for a source the core has just heard to be trusted
                nowMs += 30U;
                publish(region.remote, remote, nowMs);
                publish(region.vehicle, VehicleState{}, nowMs);
                publish(region.drive, DriveState{}, nowMs);
                decision = decide(region, nowMs, memory);
            }
            same = same && (decision.mode == CommandMode::Normal) && (decision.command.steeringPct == sdv::host::commandedSteeringPct(remote));
        }
    }
    check(same, "rear view: the steering with the trim is the core's command, over the whole range of steering and trim");
    const auto& table = sdv::calibration::kSteeringWheelTable;
    bool points = true;
    for (const auto& point : table) {
        points = points && (sdv::host::frontDeciDeg(static_cast<int8_t>(point.wheelPct)) == static_cast<int16_t>(std::lround(point.angleDeg * 10.0F)));
    }
    const int16_t between = sdv::host::frontDeciDeg(static_cast<int8_t>((table[3].wheelPct + table[4].wheelPct) / 2.0F));
    check(points && (sdv::host::frontDeciDeg(-100) == kRearRequestMaxDeciDeg) && (2 * between == static_cast<int16_t>(std::lround((table[3].angleDeg + table[4].angleDeg) * 10.0F))),
          "rear view: the front angle is the steering table's, at its points and between them; full left is the largest angle");
}

void testRearView()
{
    Region& region = filled(1000U, 0U, 0U, 0U);   // gear D
    MotionState motion;
    motion.counter = 0x12345U;
    motion.validity = static_cast<uint8_t>(kMotionAccelValid | kMotionSteeringValid);
    motion.frontSteerDeciDeg = -87;
    publish(region.motion, motion, 1000U);
    RearSteerReport report;
    report.ageLastMs = 61U;
    publish(region.rear, report, 1000U);
    shm_vehicle view{};
    sdv::ui::VehicleReader reader(view);
    sdv::host::updateGuestView(&region, 1010U, view);
    static_cast<void>(reader.read(0.1));
    const sdv::ui::RearData& rear = reader.rear();
    check(rear.current && (rear.gear == 'D') && (rear.frontDeciDeg == sdv::host::frontDeciDeg(-20)) && (rear.frontDeciDeg > 0) && (rear.motionCounter == 0x12345U) &&
              (rear.ageMs == 61U) && !rear.applying,
          "rear view: the gear, the front angle commanded for the driver's steering (20 % left), the newest sample's counter and the core's report reach the guest");
    sdv::host::updateGuestView(&region, 1000U + sdv::host::kViewStaleMs + 1U, view);
    static_cast<void>(reader.read(0.2));
    check(!reader.rear().current && (reader.rear().gear == 0U), "rear view: old data is not current");

    sdv::host::RearRequestFilter filter;
    std::uint64_t word = 0U;
    reader.askRear(-30, 0x12345U);
    check(view.rear_request == 0x2345FFE2U, "rear request: the sample's lower 16 bits and the angle in one word");
    const bool oldIgnored = !filter.take(view.rear_request, 100U, word);
    reader.askRear(-30, 0x12346U);
    const bool taken = filter.take(view.rear_request, 200U, word) && (sdv::core::rearAngle(word) == -30) && (sdv::core::rearSource(word) == 0x2346U) &&
                       (sdv::core::rearNumber(word) == 1U);
    reader.askRear(-30, 0x12347U);
    const bool tooSoon = !filter.take(view.rear_request, 210U, word) && filter.take(view.rear_request, 225U, word) && (sdv::core::rearNumber(word) == 2U);
    reader.askRear(static_cast<std::int16_t>(sdv::core::kRearRequestMaxDeciDeg + 1), 0x12348U);
    const bool outOfRange = !filter.take(view.rear_request, 300U, word) && (filter.refused() == 1U);
    check(oldIgnored && taken && tooSoon && outOfRange && !filter.take(view.rear_request, 400U, word),
          "rear request: only a new one within the rear's range is passed on, numbered by the host, at most one every 20 ms");
}

/* The hazard button, both ways: the lights the core commands reach the guest, and its request goes to the core checked (hazard_proposals.hpp). */
void testHazardView()
{
    Region& region = filled(1000U, 0U, 0U, 0U);
    LightsReport commanded;
    commanded.lights = 0x20U;
    publish(region.lights, commanded, 1000U);
    shm_vehicle view{};
    sdv::ui::VehicleReader reader(view);
    sdv::host::updateGuestView(&region, 1010U, view);
    static_cast<void>(reader.read(0.1));
    const bool shown = reader.lightsKnown() && reader.hazardLit();
    sdv::host::updateGuestView(&region, 1000U + sdv::host::kViewStaleMs + 1U, view);
    static_cast<void>(reader.read(0.2));
    check(shown && !reader.lightsKnown() && !reader.hazardLit(), "hazard view: the commanded hazard lights reach the guest; an old report is not known");

    sdv::host::HazardRequestFilter filter;
    std::uint32_t word = 0U;
    reader.askHazard(0x00010001U);
    const bool oldIgnored = !filter.take(view.hazard_request, 100U, word);
    reader.askHazard(0x00020001U);
    const bool on = filter.take(view.hazard_request, 200U, word) && (word == sdv::core::hazardWord(1U, true));
    reader.askHazard(0x00030000U);
    const bool tooSoon = !filter.take(view.hazard_request, 300U, word) && filter.take(view.hazard_request, 400U, word) && (word == sdv::core::hazardWord(2U, false));
    reader.askHazard(0x00040005U);
    const bool junk = !filter.take(view.hazard_request, 700U, word);
    reader.askHazard(0x00000001U);
    check(oldIgnored && on && tooSoon && junk && !filter.take(view.hazard_request, 1000U, word),
          "hazard request: only a new, numbered on or off is passed on, numbered by the host, at most five a second");
}

/* The reader and a region that is not there yet, on the real shared memory of the machine that runs the test. */
/* The vehicle reports no lights (its frame's are 0): the cluster shows those the core's last command asked for, while that report is fresh. */
void testCommandedLights()
{
    std::string text;
    const ClusterState none{};
    Region& region = filled(10000, 0x00, 0x00, 1000);
    LightsReport commanded;
    commanded.lights = 0x05U;   // left indicator, low beam
    publish(region.lights, commanded, 10000);
    const ClusterState s = sdv::host::toClusterState(region, 10400, 0.1, none, freshRules(), text);   // the blink's on half
    check(s.lowBeamOn && s.turnLeft && !s.turnRight && !s.highBeamOn && !s.brakeOn, "the commanded low beam and left indicator are shown though the vehicle reports none");
    Region& later = filled(12000, 0x00, 0x00, 1000);   // the vehicle's data fresh, the lights' report two seconds old
    publish(later.lights, commanded, 10000);
    const ClusterState old = sdv::host::toClusterState(later, 12000, 0.1, none, freshRules(), text);
    check(old.linkOk && !old.lowBeamOn && !old.turnLeft, "an old report of the commanded lights shows nothing");
}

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
        const ClusterState lit = sdv::host::toClusterState(region, 10400, 0.1, none, freshRules(), text);   // the blink's on half (host clock / 400 ms even)
        check(s.lowBeamOn && !s.highBeamOn && !s.turnLeft && lit.turnLeft && !lit.turnRight && !s.brakeOn,
              "fresh data: the light bits map to the icons; an indicator blinks (dark at 10100 ms, lit at 10400 ms)");
        check(std::string(s.message) == "DRIVING", "fresh data: moving, no warning: DRIVING");
    }
    {
        Region& region = filled(10000, 0x04 | 0x01, 0, 1000);
        sdv::core::SpeedReport averaged;
        averaged.speedMmPerS = 2000U;
        averaged.windowMs = 300U;
        sdv::core::publish(region.speed, averaged, 10000U);
        const bool shown = near(sdv::host::toClusterState(region, 10100, 0.1, none, freshRules(), text).speedKmh, 7.2);
        sdv::core::publish(region.speed, averaged, 9000U);   // 1100 ms before: older than the cluster's kStaleAfterMs
        const bool oldOne = near(sdv::host::toClusterState(region, 10100, 0.1, none, freshRules(), text).speedKmh, 3.6);
        averaged.windowMs = 0U;
        sdv::core::publish(region.speed, averaged, 10000U);
        const bool noneCurrent = near(sdv::host::toClusterState(region, 10100, 0.1, none, freshRules(), text).speedKmh, 3.6);
        check(shown && oldOne && noneCurrent, "speedometer: the core's averaged speed when current; the reading itself when it is old or has no current reading");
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
        check(std::string(s.message) == "THR 42 %\nSTEER -20 %", "the driver's demands from the remote are shown, on two lines, when nothing more urgent is");
    }
    {
        const ClusterState s = sdv::host::toClusterState(filled(10000, 0x00, 0x00, 1000, 0, 30), 10100, 0.1, none, freshRules(), text);
        check(std::string(s.message) == "BRAKE 30 %\nSTEER -20 %", "with the brake pressed the first line shows the brake");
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
    testCruise();
    testGuestView();
    testVehicleReader();
    testCommandedFront();
    testRearView();
    testHazardView();
    testCommandedLights();
    testAttach();
    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
