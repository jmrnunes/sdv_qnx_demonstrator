/* The link counters (esp32/common/link_stats.hpp): gaps, restarts, silences and the relay latency on one clock. */
#include "link_stats.hpp"

#include <cstdio>

namespace {

int failures = 0;

void check(bool good, const char* what)
{
    std::printf("%s  %s\n", good ? "PASS" : "FAIL", what);
    failures += good ? 0 : 1;
}

}  // namespace

int main()
{
    using sdv::esp32::LinkStats;
    LinkStats s;
    s.heard(2, 10, 1000);
    s.heard(2, 11, 31000);
    s.heard(2, 14, 61000);
    check((s.unit(2).heard == 3) && (s.unit(2).missing == 2) && (s.unit(2).restarts == 0), "a counter gap of 3 counts 2 frames missing");
    check(s.unit(2).longestSilenceUs == 30000, "the longest silence is measured between frames heard");
    s.heard(2, 0, 700000);
    check((s.unit(2).restarts == 1) && (s.unit(2).missing == 2) && (s.unit(2).longSilences == 1), "a counter that goes back is a restart, not missing; 639 ms is a long silence");
    LinkStats w;
    w.heard(1, 5, 0xFFFFF000U);
    w.heard(1, 6, 0x00001000U);   // the microsecond clock wrapped between the two
    check((w.unit(1).longestSilenceUs == 0x2000U) && (w.unit(1).longSilences == 0), "the clock wrapping does not make a huge silence");
    s.heard(9, 1, 1);
    check(s.unit(1).heard == 0, "a unit out of range is ignored");

    LinkStats r;
    r.relayedCommand(500);
    check(r.latency().count == 0, "a command with no remote frame before it is not paired");
    for (uint32_t k = 0; k < 99; ++k) {
        r.remoteFrame(k * 30000U);
        r.relayedCommand(k * 30000U + 2100U);
    }
    r.remoteFrame(3000000);
    r.relayedCommand(3000000 + 9000);
    const LinkStats::Latency l = r.latency();
    check((l.count == 100) && (l.medianUs == 2250) && (l.maxUs == 9000), "median to the bin edge (2.1 ms in the 2.0-2.25 bin), maximum exact");
    check(l.p99Us == 2250, "99th percentile of 99 at 2.1 ms and one at 9 ms is the 2.25 ms bin");
    r.remoteFrame(4000000);
    r.remoteFrame(4030000);
    r.relayedCommand(4031000);
    check((r.latency().unpaired == 1) && (r.latency().count == 101) && (r.latency().maxUs == 9000), "a remote frame with no command before the next is unpaired; the command pairs with the latest");
    r.remoteFrame(5000000);
    r.relayedCommand(5000000 + 80000);
    check((r.latency().maxUs == 80000) && (r.latency().p99Us <= 50000), "a delay past the last bin keeps its exact maximum");
    r.newWindow();
    check((r.latency().count == 0) && (r.latency().unpaired == 0) && (r.latency().maxUs == 0), "a new window starts the latency again");

    std::printf("%s\n", (failures == 0) ? "all checks passed" : "CHECKS FAILED");
    return (failures == 0) ? 0 : 1;
}
