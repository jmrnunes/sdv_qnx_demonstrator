/* Runs a selection of tests one after the other at the sending end and judges each by what the safety core answers (docs/architecture/fault_injection.md;
 * C++17, no operating system, no heap).
 *
 * What it can see is the core's drive commands as they arrive: whether they keep coming, and whether they carry the safe-state flag. So a verdict is about the
 * core's reaction only. That the core refused a damaged or repeated frame, and why, is not in the commands: it is in the auditor's record on the Pi. A test
 * that expects no reaction therefore passes also if nothing damaged ever arrived.
 *
 * A test starts when the core has been in normal mode for kSettleMs (so that the one before is over), and is given up after kReadyTimeoutMs without that. It is
 * observed for its duration and kObserveMs more. It passes if the commands never stopped and either the safe state came and was left again, for a test that
 * expects it, or the safe state never came, for a test that expects no reaction. */
#ifndef SDV_INJECTION_RUNNER_HPP
#define SDV_INJECTION_RUNNER_HPP
#include <cstdint>

#include "catalogue.hpp"
#include "injector.hpp"

namespace sdv::injection {

/* Which tests to run: bit k stands for kCatalogue[k]. */
using Selection = std::uint32_t;
static_assert(kTestCount <= 32U, "a selection holds one bit per test");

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
    std::uint8_t passed = 0U;
    std::uint8_t failed = 0U;
    std::uint8_t notRun = 0U;
};

class Runner {
public:
    static constexpr std::uint32_t kSettleMs = 2000U;          // normal mode for this long before a test starts
    static constexpr std::uint32_t kReadyTimeoutMs = 10000U;   // waiting longer than this for that: the test is not run
    static constexpr std::uint32_t kObserveMs = 1500U;         // watched this long after the test is over
    static constexpr std::uint32_t kCommandGapMs = 500U;       // no command for this long: the commands have stopped

    /* Takes a selection of tests to run. False if it is empty or a run is going on. */
    bool begin(Selection selection, std::uint32_t nowMs) noexcept;

    bool busy() const noexcept { return state_ != State::Idle; }

    /* A drive command of the safety core arrived. */
    void command(bool safeState, std::uint32_t nowMs) noexcept;

    /* Call often; starts the tests in `injector` and returns what happened, one event at a time. */
    Event poll(Injector& injector, std::uint32_t nowMs) noexcept;

private:
    enum class State : std::uint8_t { Idle, Waiting, Running, Finishing };

    const Test* next() noexcept;   // takes the first test left out of the selection, nullptr if none
    void wait(std::uint32_t nowMs) noexcept;
    Event finish(const Injector& injector, std::uint32_t nowMs) noexcept;

    State state_ = State::Idle;
    Selection left_ = 0U;
    const Test* test_ = nullptr;
    std::uint32_t waitingSinceMs_ = 0U;
    std::uint32_t startedMs_ = 0U;

    bool haveCommand_ = false;
    bool safeState_ = false;
    std::uint32_t lastCommandMs_ = 0U;
    std::uint32_t normalSinceMs_ = 0U;   // the commands have been normal, without a stop, since then

    bool commandsStopped_ = false;
    bool safeStateSeen_ = false;
    std::uint32_t safeStateAfterMs_ = 0U;
    std::uint32_t normalAfterMs_ = 0U;

    std::uint8_t passed_ = 0U;
    std::uint8_t failed_ = 0U;
    std::uint8_t notRun_ = 0U;
};

}  // namespace sdv::injection
#endif
