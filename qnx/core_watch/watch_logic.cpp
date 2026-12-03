#include "watch_logic.hpp"

namespace sdv::watch {

uint32_t CoreWatch::poll(const Heartbeat& seen, uint64_t nowMs) noexcept
{
    if (!seen.readable || (seen.pid == 0U)) {
        pid_ = 0U;
        return 0U;
    }
    const bool newProcess = seen.pid != pid_;
    if (newProcess || (seen.beats != beats_)) {
        limitMs_ = newProcess ? kStartMs : kStallMs;
        pid_ = seen.pid;
        beats_ = seen.beats;
        sinceMs_ = nowMs;
        return 0U;
    }
    if ((nowMs - sinceMs_) < limitMs_) {
        return 0U;
    }
    sinceMs_ = nowMs;
    limitMs_ = kStartMs;
    return pid_;
}

}  // namespace sdv::watch
