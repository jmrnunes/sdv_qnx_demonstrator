#include "agent_logic.hpp"

namespace sdv::fault {

using sdv::injection::PiFault;

AgentLogic::Step AgentLogic::poll(uint16_t testCode, uint64_t nowMs) noexcept
{
    Step step;
    const sdv::injection::Test* const test = sdv::injection::findTest(testCode);
    if ((test != nullptr) && (test->piFault != PiFault::None)) {
        const bool fresh = (testCode != code_) || ((nowMs - seenMs_) > kRearmMs);
        if (fresh) {
            code_ = testCode;
            step.start = test->piFault;
            step.durationMs = test->durationMs;
            reportUntilMs_ = nowMs + ((test->piFault == PiFault::KillCore) ? kKillTailMs : (static_cast<uint64_t>(test->durationMs) + kTailMs));
        }
        seenMs_ = nowMs;
    }
    step.report = (nowMs < reportUntilMs_) ? code_ : static_cast<uint16_t>(0U);
    return step;
}

}  // namespace sdv::fault
