/* Runs a selection of tests one after the other, or tests picked at random (a chaos run), at the sending end (docs/architecture/fault_injection.md; C++17, no operating system, no heap). For each it
 * has the injector set up the situation, waits for it, starts the test and hands the safety core's drive commands to the judge (judge.hpp).
 *
 * What it can see is those commands as they arrive and the true speed of the simulated vehicle. So a verdict is about the core's commands only. That the core
 * refused a damaged or repeated frame, and why, is not in them: it is in the auditor's record on the Pi. A test that expects no reaction therefore passes
 * also if nothing damaged ever arrived.
 *
 * A test with a fault inside the Pi passes only if a command of the core carried the test's number, which is how the Pi reports that the fault was carried
 * out; if its rule is met without that, it is reported as not run.
 *
 * A test starts when its situation has been set for kPrepareMs, the core has been in normal mode for kSettleMs and, if the test needs it, the simulated
 * vehicle is moving; it is given up after kReadyTimeoutMs without that.
 *
 * A chaos run picks its tests, and a pause of up to kChaosPauseMs before each, from a seed: the same seed gives the same list again, so a run that found
 * something can be repeated. The timing on a real link is not repeated, and one test runs at a time: faults are not laid over each other. It is watched for its duration and kObserveMs more. It passes if the injector changed
 * frames (for a test that does so), the commands never stopped (unless that is what its rule measures) and the judge finds its rule met. */
#ifndef SDV_INJECTION_RUNNER_HPP
#define SDV_INJECTION_RUNNER_HPP
#include <cstdint>

#include "catalogue.hpp"
#include "injector.hpp"
#include "judge.hpp"

namespace sdv::injection {

/* Which tests to run: bit k stands for kCatalogue[k]. */
using Selection = std::uint64_t;
static_assert(kTestCount <= 64U, "a selection holds one bit per test");

Selection selectAll() noexcept;
Selection selectTest(std::uint16_t id) noexcept;   // empty if there is no such test
Selection selectGroup(Group group) noexcept;

enum class Verdict : std::uint8_t { Pass, Fail, NotRun };

enum class EventKind : std::uint8_t { Nothing, Started, Finished, Done };

/* What happened. `test` is set for Started and Finished; the result fields for Finished; the three counts for Done. */
struct Event {
    EventKind kind = EventKind::Nothing;
    const Test* test = nullptr;
    Verdict verdict = Verdict::NotRun;
    const char* reason = "";               // why it failed or was not run
    bool safeStateSeen = false;
    std::uint32_t safeStateAfterMs = 0U;   // from the start of the test
    std::uint32_t normalAfterMs = 0U;      // from the start of the test, if the safe state was left again
    std::uint32_t framesAffected = 0U;
    bool rearActed = false;                // the rear wheels corrected, for a rule that asks it
    std::uint32_t rearAfterMs = 0U;        // from the start of the change of the motion data
    std::uint32_t longestGapMs = 0U;       // the longest time without a command during the test
    bool piReported = false;               // the Pi reported that it carried out the test's fault
    std::uint8_t passed = 0U;
    std::uint8_t failed = 0U;
    std::uint8_t notRun = 0U;
    std::uint32_t seed = 0U;               // of the chaos run this belongs to, 0 for none
};

class Runner {
public:
    static constexpr std::uint32_t kPrepareMs = 3000U;         // the situation is set this long before a test starts
    static constexpr std::uint32_t kSettleMs = 2000U;          // normal mode for this long before a test starts
    static constexpr std::uint32_t kReadyTimeoutMs = 10000U;   // waiting longer than this for that: the test is not run
    static constexpr std::uint32_t kObserveMs = 1500U;         // watched this long after the test is over
    static constexpr std::uint32_t kCommandGapMs = 500U;       // no command for this long: the commands have stopped
    static constexpr std::uint16_t kMovingMmPerS = 200U;       // at least this fast counts as moving
    static constexpr std::uint32_t kChaosPauseMs = 3000U;      // a chaos run waits up to this much longer before a test
    static constexpr std::uint8_t kChaosMost = 200U;           // tests in one chaos run

    /* Takes a selection of tests to run. False if it is empty or a run is going on. */
    bool begin(Selection selection, std::uint32_t nowMs) noexcept;

    /* Starts a chaos run of `tests` tests. False if the seed is 0, the number is 0 or above kChaosMost, or a run is going on. */
    bool beginChaos(std::uint32_t seed, std::uint8_t tests, std::uint32_t nowMs) noexcept;

    bool busy() const noexcept { return state_ != State::Idle; }

    /* A drive command of the safety core arrived. */
    void command(const Observation& command, std::uint32_t nowMs) noexcept;

    /* Call often; starts the tests in `injector` and returns what happened, one event at a time. */
    Event poll(Injector& injector, std::uint32_t nowMs) noexcept;

private:
    enum class State : std::uint8_t { Idle, Waiting, Running, Finishing };

    const Test* next() noexcept;   // the next test of the selection or of the chaos run, nullptr if none is left
    std::uint32_t draw() noexcept;   // the next number of the chaos run's sequence
    void start(std::uint32_t nowMs) noexcept;
    void wait(std::uint32_t nowMs) noexcept;
    Event finish(const Injector& injector, std::uint32_t nowMs) noexcept;

    State state_ = State::Idle;
    Selection left_ = 0U;
    std::uint32_t seed_ = 0U;        // 0: no chaos run
    std::uint32_t random_ = 0U;
    std::uint32_t pauseMs_ = 0U;
    std::uint8_t chaosLeft_ = 0U;
    const Test* test_ = nullptr;
    std::uint32_t waitingSinceMs_ = 0U;
    std::uint32_t startedMs_ = 0U;

    bool prepared_ = false;
    bool haveCommand_ = false;
    bool safeState_ = false;
    std::uint16_t speedMmPerS_ = 0U;
    std::uint32_t lastCommandMs_ = 0U;
    std::uint32_t normalSinceMs_ = 0U;   // the commands have been normal, without a stop, since then

    bool commandsStopped_ = false;
    bool piReported_ = false;
    Judge judge_;

    std::uint8_t passed_ = 0U;
    std::uint8_t failed_ = 0U;
    std::uint8_t notRun_ = 0U;
};

}  // namespace sdv::injection
#endif
