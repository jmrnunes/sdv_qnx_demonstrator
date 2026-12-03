/* Native test of the core watch's decisions. Prints PASS or FAIL for each check and exits 1 on any failure. */
#include <cstdint>
#include <cstdio>

#include "watch_logic.hpp"

using namespace sdv::watch;

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) {
        ++failures;
    }
}

Heartbeat core(uint32_t pid, uint64_t beats)
{
    Heartbeat seen;
    seen.readable = true;
    seen.pid = pid;
    seen.beats = beats;
    return seen;
}

}  // namespace

int main()
{
    CoreWatch alive;
    bool quiet = true;
    for (uint64_t t = 0U; t < 5000U; t += 10U) {
        quiet = quiet && (alive.poll(core(7U, t / 45U), t) == 0U);
    }
    check(quiet, "a core that commands every 45 ms is left alone");

    CoreWatch hung;
    hung.poll(core(7U, 1U), 1000U);
    hung.poll(core(7U, 2U), 1030U);
    check((hung.poll(core(7U, 2U), 1030U + kStallMs - 1U) == 0U) && (hung.poll(core(7U, 2U), 1030U + kStallMs) == 7U), "one that stops is ended after the limit");
    check((hung.poll(core(7U, 2U), 1030U + kStallMs + kStartMs - 1U) == 0U) && (hung.poll(core(7U, 2U), 1030U + kStallMs + kStartMs) == 7U),
          "still there and silent, it is named again only after the start allowance");
    check(hung.poll(core(8U, 0U), 3000U) == 0U, "a new process starts afresh");
    check((hung.poll(core(8U, 0U), 3000U + kStartMs - 1U) == 0U) && (hung.poll(core(8U, 0U), 3000U + kStartMs) == 8U),
          "a new core that never commands is ended after the start allowance, not sooner");

    CoreWatch restarted;
    restarted.poll(core(7U, 100U), 1000U);
    restarted.poll(core(7U, 101U), 1030U);
    check((restarted.poll(core(9U, 0U), 1100U) == 0U) && (restarted.poll(core(9U, 0U), 1100U + kStallMs + 1U) == 0U),
          "a restarted core is not judged by the silence of the one before it");
    CoreWatch none;
    check((none.poll(Heartbeat{}, 1000U) == 0U) && (none.poll(Heartbeat{}, 60000U) == 0U) && (none.poll(core(0U, 0U), 61000U) == 0U), "with no core nothing is ended");
    std::printf("%s\n", failures == 0 ? "all checks passed" : "SOME CHECKS FAILED");
    return failures == 0 ? 0 : 1;
}
