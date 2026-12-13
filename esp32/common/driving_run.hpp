/* A run of the fault injection tests while the vehicle is being driven (docs/architecture/fault_injection.md; C++17, no operating system, no heap). The tests of
 * the catalogue that inject something are called one after the other; the driver keeps the controls. A test is called only once the driving meets the situation
 * its catalogue entry starts from (moving, a gear, a turn, the rally switch) and the safety core has been commanding normally for a while; if that does not
 * happen in time the test is skipped. Tests that are only something the driver does are not part of a run. No verdict is made here.
 *
 * A stress run picks tests at random and grows harder with time, in three phases of kPhaseMs: single tests with the usual pause; single tests close together;
 * and two at once, the vehicle running tests that only concern itself while the remote runs, on its own clock from the same request, tests on its own frames.
 * The tests that restart or hang the Linux guest are left out: after a few the partition guardian switches the guest, and with it the buttons, off.
 *
 * A run of the vehicle alone (the real truck, with no injection on the remote) goes round the tests the vehicle can carry by itself, faults on its own frames
 * and values and faults inside the Pi, in the catalogue's order, again and again until it is stopped. It leaves out the tests that need the remote, and those
 * that restart or hang the guest, for the same reason as a stress run: Stop is a button of the guest. */
#pragma once

#include <cstddef>
#include <cstdint>

#include "catalogue.hpp"

namespace sdv::sim {

/* What the driving is like now. */
struct Situation {
    bool normal = false;        // the core's commands arrive and none says safe state
    uint16_t speedMmPerS = 0;
    char gear = 'P';            // engaged
    int8_t steeringPct = 0;     // what the driver asks, positive left
    bool rally = false;         // the driver's rally switch
};

enum class RunStep : uint8_t {
    Nothing,
    Waiting,    // for `test`: reported once, when its turn comes
    Call,       // call `test` now
    Skipped,    // the situation for `test` did not come in time
    Done,
};

struct RunEvent {
    RunStep step = RunStep::Nothing;
    const sdv::injection::Test* test = nullptr;
};

/* True if a test puts a fault somewhere, so that a run can include it. */
bool injectsSomething(const sdv::injection::Test& test) noexcept;

/* True if a run of the vehicle alone includes the test. */
bool inVehicleAloneRun(const sdv::injection::Test& test) noexcept;

/* True if the driving is what `test` starts from. */
bool situationMet(const sdv::injection::Test& test, const Situation& now) noexcept;

/* Who runs, and how. */
enum class RunKind : uint8_t {
    Sequence,        // every injecting test once, in the catalogue's order
    Stress,          // the vehicle's side of a stress run
    StressPartner,   // the remote's side: nothing until the last phase
    VehicleAlone,    // the vehicle's own tests and the Pi's, round and round until stopped
};

class DrivingRun {
public:
    static constexpr uint32_t kPhaseMs = 120000;    // of a stress run, three of them
    static constexpr uint32_t kClosePauseMs = 1000; // between tests in the second phase
    static constexpr uint32_t kPairPauseMs = 500;   // and in the third
    static constexpr uint32_t kStressWaitMs = 8000; // a stress run waits no longer than this for a situation
    static constexpr uint32_t kPauseMs = 4000;      // between the end of a test and the call of the next, at least
    static constexpr uint32_t kNormalMs = 2000;     // the core commanding normally this long before a call
    static constexpr uint32_t kWaitMs = 30000;      // a test whose situation does not come within this is skipped
    static constexpr uint16_t kMovingMmPerS = 200;

    /* `seed` chooses the tests of a stress run: the same seed, the same order. */
    void begin(uint32_t nowMs, RunKind kind = RunKind::Sequence, uint32_t seed = 1) noexcept;
    void stop() noexcept { active_ = false; }
    bool active() const noexcept { return active_; }
    /* The phase of a stress run at `nowMs`, 1 to 3. */
    uint8_t phase(uint32_t nowMs) const noexcept;

    /* Call often. `testRunning`: a test is in hand on this board. */
    RunEvent step(const Situation& now, bool testRunning, uint32_t nowMs) noexcept;

private:
    bool active_ = false;
    bool announced_ = false;
    size_t next_ = 0;
    uint32_t idleSinceMs_ = 0;     // since when no test runs
    uint32_t normalSinceMs_ = 0;   // 0: not normal now
    uint32_t waitSinceMs_ = 0;
    uint32_t beganMs_ = 0;
    uint32_t random_ = 1;
    RunKind kind_ = RunKind::Sequence;
    const sdv::injection::Test* chosen_ = nullptr;   // the test whose turn it is

    const sdv::injection::Test* choose(uint32_t nowMs) noexcept;
};

}  // namespace sdv::sim
