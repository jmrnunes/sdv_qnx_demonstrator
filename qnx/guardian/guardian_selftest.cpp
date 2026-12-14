/* Native test of the partition guardian's decisions. Prints PASS or FAIL for each check and exits 1 on any failure. */
#include <cstdint>
#include <cstdio>

#include "guardian_logic.hpp"
#include "guardian_notice.hpp"

using namespace sdv::guardian;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) {
        ++failures;
    }
}

Guest guest(uint32_t pid, bool haveFrame, uint64_t frame, uint64_t cpuMs = 0U, bool haveCpu = true)
{
    Guest g;
    g.pid = pid;
    g.haveFrame = haveFrame;
    g.frame = frame;
    g.haveCpu = haveCpu;
    g.cpuMs = cpuMs;
    return g;
}

/* Runs a guest from `fromMs` to `toMs`, a poll every 500 ms; it draws if `draws` and uses `sharePct` of a processor. Returns the first decision to act. */
Decision run(Guardian& guardian, uint32_t pid, uint64_t fromMs, uint64_t toMs, bool draws, uint32_t sharePct, uint64_t* atMs = nullptr)
{
    for (uint64_t t = fromMs; t <= toMs; t += 500U) {
        const Decision d = guardian.poll(guest(pid, draws, draws ? t : 0U, ((t - fromMs) * sharePct) / 100U), t);
        if (d.action != Action::None) {
            if (atMs != nullptr) {
                *atMs = t;
            }
            return d;
        }
    }
    return Decision{};
}

}  // namespace

int main()
{
    Guardian good;
    check(run(good, 5U, 1000U, 400000U, true, 70U).action == Action::None, "a guest that draws and stays in its budget is left alone");

    Guardian silent;
    uint64_t at = 0U;
    const Decision never = run(silent, 5U, 1000U, 100000U, false, 50U, &at);
    check((never.action == Action::Restart) && (never.reason == Reason::NoFirstFrame) && (at == 1000U + kBootMs), "no first frame: restarted after the start allowance");
    check(silent.poll(guest(5U, false, 0U), at + 60000U).action == Action::None, "asked for once for a process");

    Guardian stopped;
    run(stopped, 5U, 1000U, 20000U, true, 50U);
    Decision d;
    uint64_t t = 20000U;
    while ((d.action == Action::None) && (t < 40000U)) {
        t += 500U;
        d = stopped.poll(guest(5U, true, 20000U, 9500U), t);
    }
    check((d.action == Action::Restart) && (d.reason == Reason::FramesStopped) && (t == 20000U + kStaleMs), "frames that stop: restarted after the stale limit");

    Guardian stale;   // a new process while the old region still shows its last frame
    stale.poll(guest(6U, true, 777U), 1000U);
    check((stale.poll(guest(6U, true, 777U), 1000U + kStaleMs + 500U).action == Action::None) && (stale.poll(guest(6U, true, 777U), 1000U + kBootMs).reason == Reason::NoFirstFrame),
          "the frame left by the process before is not a frame of the new one");

    Guardian busy;
    const Decision over = run(busy, 5U, 1000U, 60000U, true, kBudgetPct + 20U, &at);
    check((over.action == Action::Restart) && (over.reason == Reason::OverBudget) && (at <= 1000U + kBudgetWindowMs + 1000U), "over the processor budget for a window: restarted");
    Guardian blind;
    bool quiet = true;
    for (uint64_t u = 1000U; u < 60000U; u += 500U) {
        quiet = quiet && (blind.poll(guest(5U, true, u, 0U, false), u).action == Action::None);
    }
    check(quiet, "processor time that cannot be read is not held against the guest");

    Guardian repeated;
    uint64_t from = 1000U;
    for (uint32_t pid = 10U; pid < 10U + kMostRestarts; ++pid) {
        const Decision r = run(repeated, pid, from, from + 60000U, false, 10U, &at);
        check(r.action == Action::Restart, "one of the first three restarts");
        from = at + 1000U;
    }
    const Decision fourth = run(repeated, 20U, from, from + 60000U, false, 10U);
    check((fourth.action == Action::SwitchOff) && repeated.switchedOff() && (repeated.restarts() == kMostRestarts), "a fourth within five minutes switches the guest off");
    check(run(repeated, 21U, from + 100000U, from + 200000U, false, 10U).action == Action::None, "switched off, it stays off");

    Guardian apart;
    from = 1000U;
    bool restarts = true;
    for (uint32_t pid = 30U; pid < 36U; ++pid) {
        restarts = restarts && (run(apart, pid, from, from + 60000U, false, 10U, &at).action == Action::Restart);
        from = at + kRememberMs / 2U;
    }
    check(restarts && !apart.switchedOff(), "restarts far enough apart never switch it off");

    sdv::guardian::Notice told;   // the notice in a pulse's value (guardian_notice.hpp)
    told.restarts = 70000U;       // beyond 16 bits: only the last 16 travel
    told.reason = 3U;
    told.off = true;
    const sdv::guardian::Notice heard = sdv::guardian::unpackNotice(sdv::guardian::packNotice(told));
    check((heard.restarts == (70000U & 0xFFFFU)) && (heard.reason == 3U) && heard.off, "a notice comes through a pulse's value: restarts (last 16 bits), reason, off");
    const sdv::guardian::Notice empty = sdv::guardian::unpackNotice(sdv::guardian::packNotice(sdv::guardian::Notice{}));
    check((empty.restarts == 0U) && (empty.reason == 0U) && !empty.off, "an empty notice stays empty");
    std::printf("%s\n", failures == 0 ? "all checks passed" : "SOME CHECKS FAILED");
    return failures == 0 ? 0 : 1;
}
