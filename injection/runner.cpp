#include "runner.hpp"

namespace sdv::injection {

Selection selectAll() noexcept
{
    Selection selection = 0U;
    for (std::size_t k = 0U; k < kTestCount; ++k) {
        selection |= static_cast<Selection>(1U) << k;
    }
    return selection;
}

Selection selectTest(std::uint16_t id) noexcept
{
    for (std::size_t k = 0U; k < kTestCount; ++k) {
        if (kCatalogue[k].id == id) {
            return static_cast<Selection>(1U) << k;
        }
    }
    return 0U;
}

Selection selectGroup(Group group) noexcept
{
    Selection selection = 0U;
    for (std::size_t k = 0U; k < kTestCount; ++k) {
        if (kCatalogue[k].group == group) {
            selection |= static_cast<Selection>(1U) << k;
        }
    }
    return selection;
}

const Test* Runner::next() noexcept
{
    for (std::size_t k = 0U; k < kTestCount; ++k) {
        const Selection bit = static_cast<Selection>(1U) << k;
        if ((left_ & bit) != 0U) {
            left_ &= ~bit;
            return &kCatalogue[k];
        }
    }
    return nullptr;
}

void Runner::wait(std::uint32_t nowMs) noexcept
{
    test_ = next();
    waitingSinceMs_ = nowMs;
    state_ = (test_ != nullptr) ? State::Waiting : State::Finishing;
}

bool Runner::begin(Selection selection, std::uint32_t nowMs) noexcept
{
    if (busy() || ((selection & selectAll()) == 0U)) {
        return false;
    }
    left_ = selection;
    passed_ = 0U;
    failed_ = 0U;
    notRun_ = 0U;
    wait(nowMs);
    return true;
}

void Runner::command(bool safeState, std::uint32_t nowMs) noexcept
{
    const bool stoppedBefore = !haveCommand_ || ((nowMs - lastCommandMs_) > kCommandGapMs);
    if (!safeState && (stoppedBefore || safeState_)) {
        normalSinceMs_ = nowMs;
    }
    if (state_ == State::Running) {
        if (safeState && !safeStateSeen_) {
            safeStateSeen_ = true;
            safeStateAfterMs_ = nowMs - startedMs_;
        }
        if (!safeState && safeState_) {
            normalAfterMs_ = nowMs - startedMs_;
        }
    }
    haveCommand_ = true;
    safeState_ = safeState;
    lastCommandMs_ = nowMs;
}

Event Runner::finish(const Injector& injector, std::uint32_t nowMs) noexcept
{
    Event event;
    event.kind = EventKind::Finished;
    event.test = test_;
    event.safeStateSeen = safeStateSeen_;
    event.safeStateAfterMs = safeStateAfterMs_;
    event.normalAfterMs = normalAfterMs_;
    event.framesAffected = injector.framesAffected();
    event.verdict = Verdict::Fail;
    if (event.framesAffected == 0U) {
        event.reason = "the injector changed no frame";
    } else if (commandsStopped_) {
        event.reason = "the core's commands stopped";
    } else if (!test_->expectsSafeState && safeStateSeen_) {
        event.reason = "the core went to its safe state, no reaction was expected";
    } else if (test_->expectsSafeState && !safeStateSeen_) {
        event.reason = "the core did not go to its safe state";
    } else if (safeState_) {
        event.reason = "the core was still in its safe state after the test";
    } else {
        event.verdict = Verdict::Pass;
    }
    if (event.verdict == Verdict::Pass) {
        ++passed_;
    } else {
        ++failed_;
    }
    wait(nowMs);
    return event;
}

Event Runner::poll(Injector& injector, std::uint32_t nowMs) noexcept
{
    Event event;
    const bool commandsComing = haveCommand_ && ((nowMs - lastCommandMs_) <= kCommandGapMs);
    switch (state_) {
        case State::Idle:
            break;
        case State::Waiting:
            // normal for long enough, counted from no earlier than the moment this test's turn came, so that tests are apart
            if (commandsComing && !safeState_ && ((nowMs - normalSinceMs_) >= kSettleMs) && ((nowMs - waitingSinceMs_) >= kSettleMs) && injector.start(test_->id, nowMs)) {
                state_ = State::Running;
                startedMs_ = nowMs;
                commandsStopped_ = false;
                safeStateSeen_ = false;
                safeStateAfterMs_ = 0U;
                normalAfterMs_ = 0U;
                event.kind = EventKind::Started;
                event.test = test_;
            } else if ((nowMs - waitingSinceMs_) >= kReadyTimeoutMs) {
                event.kind = EventKind::Finished;
                event.test = test_;
                event.verdict = Verdict::NotRun;
                event.reason = commandsComing ? "the core was not in normal mode for long enough" : "no command from the core arrives";
                ++notRun_;
                wait(nowMs);
            }
            break;
        case State::Running:
            commandsStopped_ = commandsStopped_ || !commandsComing;
            if ((nowMs - startedMs_) >= (static_cast<std::uint32_t>(test_->durationMs) + kObserveMs)) {
                event = finish(injector, nowMs);
            }
            break;
        case State::Finishing:
            event.kind = EventKind::Done;
            event.passed = passed_;
            event.failed = failed_;
            event.notRun = notRun_;
            state_ = State::Idle;
            break;
    }
    return event;
}

}  // namespace sdv::injection
