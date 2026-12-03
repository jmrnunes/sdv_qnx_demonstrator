/* Native test of the fault agent's decisions and of its report. Prints PASS or FAIL for each check and exits 1 on any failure. What the faults do to a real
 * core is seen only on the Pi; the whole loop with imitated faults is in qnx/safety_core/core_selftest.cpp. */
#include <cstdint>
#include <iostream>

#include "agent_logic.hpp"
#include "fault_report.hpp"

using namespace sdv::fault;
using sdv::injection::PiFault;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::cout << (ok ? "PASS  " : "FAIL  ") << what << '\n';
    if (!ok) {
        ++failures;
    }
}

}  // namespace

int main()
{
    AgentLogic idle;
    bool quiet = true;
    for (const uint16_t code : {uint16_t{0U}, uint16_t{1U}, uint16_t{6U}, uint16_t{18U}, uint16_t{99U}}) {
        const AgentLogic::Step step = idle.poll(code, 1000U);
        quiet = quiet && (step.start == PiFault::None) && (step.report == 0U);
    }
    check(quiet, "no code, a test made by the injector board alone and an unknown number: nothing is done or reported");

    AgentLogic agent;
    AgentLogic::Step step = agent.poll(21U, 1000U);
    check((step.start == PiFault::LoadBelow) && (step.durationMs == 2000U) && (step.report == 21U), "a code starts its fault once, for the test's duration, and reports it");
    bool again = false;
    for (uint64_t t = 1001U; t < 3000U; ++t) {
        again = again || (agent.poll(21U, t).start != PiFault::None);
    }
    check(!again && (agent.poll(0U, 3999U).report == 21U) && (agent.poll(0U, 4000U).report == 0U),
          "it is not started again while the code stays, and the report ends 1 s after the fault");
    check(agent.poll(21U, 6000U).start == PiFault::None, "the same code back within 4 s: the same appearance");
    check(agent.poll(21U, 10001U).start == PiFault::LoadBelow, "the same code after more than 4 s away: a new one");
    check(agent.poll(22U, 10002U).start == PiFault::LoadAbove, "another code: its fault at once");

    AgentLogic killer;
    check(killer.poll(20U, 1000U).start == PiFault::KillCore, "kill: started");
    check((killer.poll(0U, 1500U).report == 20U) && (killer.poll(20U, 3000U).start == PiFault::None) && (killer.poll(0U, 5999U).report == 20U) &&
              (killer.poll(0U, 6000U).report == 0U),
          "kill: the code read again from the restarted core does not kill it again; the report lasts 5 s, for the restart");
    AgentLogic driver;
    check((driver.poll(61U, 1000U).start == PiFault::KillSerialDriver) && (driver.poll(0U, 5999U).report == 61U) && (driver.poll(0U, 6000U).report == 0U),
          "the serial driver's death takes the core with it: reported for as long as a killed core");
    AgentLogic hang;
    check((hang.poll(62U, 1000U).start == PiFault::HangCore) && (hang.poll(0U, 5999U).report == 62U), "a hanging core: reported as long as a killed one");
    check((AgentLogic{}.poll(63U, 5U).start == PiFault::HangGuest) && (AgentLogic{}.poll(64U, 5U).start == PiFault::BusyGuest), "the guardian's two tests: their codes");
    check(AgentLogic{}.poll(60U, 5U).start == PiFault::WriteFromLinux, "the Linux guest's writes: their code");
    check(AgentLogic{}.poll(23U, 5U).start == PiFault::WriteDemand, "the false demand's code");

    AgentLogic missing;
    check((missing.poll(51U, 1000U).start == PiFault::KillGuest) && (missing.poll(51U, 1001U).report == 51U), "a fault in other software: started and reported");
    missing.abandon();
    check((missing.poll(51U, 1002U).report == 0U) && (missing.poll(51U, 1003U).start == PiFault::None), "a fault that could not be carried out: no longer reported, and not tried again");
    check(AgentLogic{}.poll(49U, 5U).durationMs == sdv::injection::kRunawayMs, "the runaway auditor's code, for as long as it loops");

    FaultReport report;
    note(report, 22U, 1000U);
    check(noted(report, 1000U) == 0U, "report: nothing counts before the region is marked ready");
    report.magic.store(kReportMagic);
    check((noted(report, 1000U) == 22U) && (noted(report, 1500U) == 22U) && (noted(report, 1501U) == 0U) && (noted(report, 999U) == 0U),
          "report: a note counts for 0.5 s from its time");
    note(report, 0xFFFFU, 0x123456789ABULL);
    check(noted(report, 0x123456789ABULL) == 0xFFFFU, "report: the code and the time share one word without touching each other");

    std::cout << (failures == 0 ? "all checks passed\n" : "SOME CHECKS FAILED\n");
    return failures == 0 ? 0 : 1;
}
