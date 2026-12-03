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

/* A 32 bit xorshift: the sequence is the same on the board and in the tests, which is all that is asked of it. */
std::uint32_t Runner::draw() noexcept
{
    random_ ^= random_ << 13U;
    random_ ^= random_ >> 17U;
    random_ ^= random_ << 5U;
    return random_;
}

const Test* Runner::next() noexcept
{
    pauseMs_ = 0U;
    if (seed_ != 0U) {
        if (chaosLeft_ == 0U) {
            return nullptr;
        }
        --chaosLeft_;
        const Test* const test = &kCatalogue[draw() % kTestCount];
        pauseMs_ = draw() % kChaosPauseMs;
        return test;
    }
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
    prepared_ = false;
    state_ = (test_ != nullptr) ? State::Waiting : State::Finishing;
}

bool Runner::begin(Selection selection, std::uint32_t nowMs) noexcept
{
    if (busy() || ((selection & selectAll()) == 0U)) {
        return false;
    }
    left_ = selection;
    seed_ = 0U;
    start(nowMs);
    return true;
}

bool Runner::beginChaos(std::uint32_t seed, std::uint8_t tests, std::uint32_t nowMs) noexcept
{
    if (busy() || (seed == 0U) || (tests == 0U) || (tests > kChaosMost)) {
        return false;
    }
    left_ = 0U;
    seed_ = seed;
    random_ = seed * 2654435761U;   // spread, so that neighbouring seeds do not begin alike; odd times non-zero is never zero
    chaosLeft_ = tests;
    start(nowMs);
    return true;
}

void Runner::start(std::uint32_t nowMs) noexcept
{
    passed_ = 0U;
    failed_ = 0U;
    notRun_ = 0U;
    wait(nowMs);
}

void Runner::command(const Observation& command, std::uint32_t nowMs) noexcept
{
    const bool stoppedBefore = !haveCommand_ || ((nowMs - lastCommandMs_) > kCommandGapMs);
    if (!command.safeState && (stoppedBefore || safeState_)) {
        normalSinceMs_ = nowMs;
    }
    if (state_ == State::Running) {
        judge_.observe(command, nowMs - startedMs_);
        piReported_ = piReported_ || ((command.testTag & static_cast<std::uint16_t>(~kBreachBit)) == test_->id);
    }
    haveCommand_ = true;
    safeState_ = command.safeState;
    speedMmPerS_ = command.speedMmPerS;
    lastCommandMs_ = nowMs;
}

Event Runner::finish(const Injector& injector, std::uint32_t nowMs) noexcept
{
    Event event;
    event.kind = EventKind::Finished;
    event.test = test_;
    event.seed = seed_;
    event.safeStateSeen = judge_.safeStateSeen();
    event.safeStateAfterMs = judge_.safeStateAfterMs();
    event.normalAfterMs = judge_.normalAfterMs();
    event.rearActed = judge_.rearActed();
    event.rearAfterMs = judge_.rearAfterMs();
    event.framesAffected = injector.framesAffected();
    judge_.end(nowMs - startedMs_);
    event.longestGapMs = judge_.longestGapMs();
    event.piReported = piReported_;
    event.verdict = Verdict::Fail;
    const char* const broken = judge_.failure();
    if ((test_->fault != Fault::None) && (event.framesAffected == 0U)) {
        event.reason = "the injector changed no frame";
    } else if (commandsStopped_ && (test_->check != Check::KeepsCommanding)) {
        event.reason = "the core's commands stopped";
    } else if (broken != nullptr) {
        event.reason = broken;
    } else if ((test_->piFault != PiFault::None) && !piReported_) {
        event.verdict = Verdict::NotRun;
        event.reason = "the Pi did not report the fault: is the fault agent running?";
    } else {
        event.verdict = Verdict::Pass;
    }
    if (event.verdict == Verdict::Pass) {
        ++passed_;
    } else if (event.verdict == Verdict::Fail) {
        ++failed_;
    } else {
        ++notRun_;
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
        case State::Waiting: {
            if (!prepared_) {
                prepared_ = injector.prepare(test_->id, nowMs);
            }
            // normal for long enough, with the situation set long enough: counted from when this test's turn came, so that tests are apart
            const bool settled = commandsComing && !safeState_ && ((nowMs - normalSinceMs_) >= kSettleMs) && ((nowMs - waitingSinceMs_) >= (kPrepareMs + pauseMs_));
            const bool moving = (!test_->needsMotion || (speedMmPerS_ >= kMovingMmPerS)) && (speedMmPerS_ >= test_->minSpeedMmPerS);
            if (prepared_ && settled && moving && injector.start(test_->id, nowMs)) {
                state_ = State::Running;
                startedMs_ = nowMs;
                commandsStopped_ = false;
                piReported_ = false;
                judge_.begin(*test_);
                event.kind = EventKind::Started;
                event.test = test_;
                event.seed = seed_;
            } else if ((nowMs - waitingSinceMs_) >= (kReadyTimeoutMs + pauseMs_)) {
                event.kind = EventKind::Finished;
                event.test = test_;
                event.seed = seed_;
                event.verdict = Verdict::NotRun;
                if (!commandsComing) {
                    event.reason = "no command from the core arrives";
                } else if (!settled) {
                    event.reason = "the core was not in normal mode for long enough";
                } else {
                    event.reason = "the simulated vehicle was not moving fast enough";
                }
                ++notRun_;
                wait(nowMs);
            }
            break;
        }
        case State::Running:
            commandsStopped_ = commandsStopped_ || !commandsComing;
            if ((nowMs - startedMs_) >= (static_cast<std::uint32_t>(test_->durationMs) + kObserveMs)) {
                event = finish(injector, nowMs);
            }
            break;
        case State::Finishing:
            injector.release();
            event.kind = EventKind::Done;
            event.seed = seed_;
            event.passed = passed_;
            event.failed = failed_;
            event.notRun = notRun_;
            state_ = State::Idle;
            break;
    }
    return event;
}

}  // namespace sdv::injection
