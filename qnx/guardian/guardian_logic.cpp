#include "guardian_logic.hpp"

namespace sdv::guardian {

void Guardian::watch(const Guest& guest, uint64_t nowMs) noexcept
{
    pid_ = guest.pid;
    acted_ = false;
    drawing_ = false;
    startedMs_ = nowMs;
    // the region of the process before may still be there: its last number is not a frame of this one
    frameSeen_ = guest.haveFrame;
    frame_ = guest.frame;
    frameMs_ = nowMs;
    windowOpen_ = false;
}

Decision Guardian::act(Reason reason, uint64_t nowMs) noexcept
{
    acted_ = true;
    Decision decision;
    decision.reason = reason;
    const bool tooMany = (total_ >= kMostRestarts) && ((nowMs - at_[total_ % kMostRestarts]) < kRememberMs);   // the oldest of the latest three
    if (tooMany) {
        off_ = true;
        decision.action = Action::SwitchOff;
        return decision;
    }
    at_[total_ % kMostRestarts] = nowMs;
    ++total_;
    decision.action = Action::Restart;
    return decision;
}

Decision Guardian::poll(const Guest& guest, uint64_t nowMs) noexcept
{
    if (off_ || (guest.pid == 0U)) {
        pid_ = 0U;
        return Decision{};
    }
    if (guest.pid != pid_) {
        watch(guest, nowMs);
        return Decision{};
    }
    if (acted_) {
        return Decision{};
    }
    if (guest.haveFrame && (!frameSeen_ || (guest.frame != frame_))) {
        drawing_ = true;
        frameSeen_ = true;
        frame_ = guest.frame;
        frameMs_ = nowMs;
    }
    if (!drawing_) {
        return ((nowMs - startedMs_) >= kBootMs) ? act(Reason::NoFirstFrame, nowMs) : Decision{};
    }
    if ((nowMs - frameMs_) >= kStaleMs) {
        return act(Reason::FramesStopped, nowMs);
    }
    // the budget is judged only once the guest draws: its start takes what it takes
    if (!guest.haveCpu) {
        windowOpen_ = false;
    } else if (!windowOpen_) {
        windowOpen_ = true;
        windowMs_ = nowMs;
        windowCpuMs_ = guest.cpuMs;
    } else if ((nowMs - windowMs_) >= kBudgetWindowMs) {
        const bool over = ((guest.cpuMs - windowCpuMs_) * 100U) > ((nowMs - windowMs_) * kBudgetPct);
        windowMs_ = nowMs;
        windowCpuMs_ = guest.cpuMs;
        if (over) {
            return act(Reason::OverBudget, nowMs);
        }
    }
    return Decision{};
}

}  // namespace sdv::guardian
