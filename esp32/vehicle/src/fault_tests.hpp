/* Fault injection on the truck while it is driven (env vehicle_faults only; docs/architecture/fault_injection.md, "Injection on the truck while driving").
 *
 * The truck carries the injection station of the bench boards (esp32/common/inject_station.hpp) and a run of the vehicle alone (driving_run.hpp): the tests it
 * can carry by itself, faults on its own frame and readings and faults inside the Pi, round and round until it is stopped. The remote injects nothing.
 * The run is started and stopped from the infotainment's Logs application: the safety core of a development build sends the request as a frame of type 6, and
 * the truck keeps it until the next one. Run starts the run, Stop ends it and the test in hand; Stress is not done on the truck (the remote would run its own
 * tests beside it), so it is only reported.
 *
 * Only what a test changes replaces what is real: the readings of the running test go into the frame the truck sends (injected_values.hpp), never into what the
 * truck itself acts on (its brake and motor keep the real speed). No verdict is made here; the evidence is the auditor's record on the Pi. */
#pragma once

#include <cstdint>

#include "driving_run.hpp"
#include "frame.hpp"
#include "inject_station.hpp"
#include "injector.hpp"
#include "sim_signals.hpp"

namespace sdv::vehicle {

class FaultTests {
public:
    /* A frame of the safety core of type 6 (a request of the infotainment). Each request is obeyed once, however often it is heard. */
    void request(const sdv::link::Frame& frame, uint32_t nowMs) noexcept;

    /* Moves the run on, once a period, with the driving as it is now. */
    void step(const sdv::sim::Situation& now, uint32_t nowMs) noexcept;

    /* What the test in hand changes in the readings; false when none runs. Reports the end of a test once. */
    bool inputs(uint32_t nowMs, sdv::injection::Inputs& out) noexcept;

    /* Every frame the truck sends goes through here (injection/injector.hpp): it sets the test tag and, while a test runs, damages, delays or holds back.
     * False if nothing is to be sent now. */
    bool apply(const sdv::link::Frame& frame, uint32_t nowMs, sdv::injection::Packet& out) noexcept { return station_.apply(frame, nowMs, out); }

    /* The test in hand, 0 if none; whether a run is on. */
    uint16_t running() const noexcept { return station_.running(); }
    bool runOn() const noexcept { return run_.active(); }

private:
    sdv::sim::InjectStation station_{sdv::sim::kUnitVehicle};
    sdv::sim::DrivingRun run_;
    int requestNumber_ = -1;   // of the last request obeyed
};

}  // namespace sdv::vehicle
