/* A run of the fault injection tests while the vehicle is being driven (docs/architecture/fault_injection.md; C++17, no operating system, no heap). The tests of
 * the catalogue that inject something are called one after the other; the driver keeps the controls. A test is called only once the driving meets the situation
 * its catalogue entry starts from (moving, a gear, a turn, the rally switch) and the safety core has been commanding normally for a while; if that does not
 * happen in time the test is skipped. Tests that are only something the driver does are not part of a run. No verdict is made here. */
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

/* True if the driving is what `test` starts from. */
bool situationMet(const sdv::injection::Test& test, const Situation& now) noexcept;

class DrivingRun {
public:
    static constexpr uint32_t kPauseMs = 4000;      // between the end of a test and the call of the next, at least
    static constexpr uint32_t kNormalMs = 2000;     // the core commanding normally this long before a call
    static constexpr uint32_t kWaitMs = 30000;      // a test whose situation does not come within this is skipped
    static constexpr uint16_t kMovingMmPerS = 200;

    void begin(uint32_t nowMs) noexcept;
    void stop() noexcept { active_ = false; }
    bool active() const noexcept { return active_; }

    /* Call often. `testRunning`: a test is in hand on this board. */
    RunEvent step(const Situation& now, bool testRunning, uint32_t nowMs) noexcept;

private:
    bool active_ = false;
    bool announced_ = false;
    size_t next_ = 0;
    uint32_t idleSinceMs_ = 0;     // since when no test runs
    uint32_t normalSinceMs_ = 0;   // 0: not normal now
    uint32_t waitSinceMs_ = 0;
};

}  // namespace sdv::sim
