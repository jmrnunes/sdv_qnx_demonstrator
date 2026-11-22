// jitter: how late a periodic real-time task wakes up (docs/studies, placement of the safety core: host or guest).
// The same program runs as a process on the QNX host and inside a QNX guest, so that the two can be compared.
//
// Usage: jitter <period_us> <seconds> <priority> <label> [work_us]
//   period_us  the period of the task (1000 = 1 kHz)
//   seconds    how long to measure
//   priority   SCHED_FIFO priority of the task (QNX: 1..255; the default of QNX is 10)
//   label      free text printed in the result line
//   work_us    optional busy work done in every period, to look like a control loop (default 0)
//
// Every period the task sleeps until an absolute time (clock_nanosleep with TIMER_ABSTIME), then records how late it
// woke up. The lateness is the number measured: min, mean, percentiles, maximum, and how many wake-ups were later than
// 100 us, 500 us, 1 ms and 5 ms. The first second is not counted (start-up).
// The QNX clock period (the tick) is 1000 us and cannot be changed on this system (ClockPeriod: not supported), and a
// task cannot wake up more precisely than the tick. So the lateness has a constant part that depends on where the period
// falls against the tick; the figure to compare between runs is the spread (max - min, p99 - p50), not the mean.
// Units are in the names: ...Ns nanoseconds, ...Us microseconds.
#include <pthread.h>
#include <sched.h>
#include <time.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {

constexpr int64_t kNsPerS = 1000000000;
constexpr int64_t kNsPerUs = 1000;
// TIMER_ABSTIME is an unsigned constant on QNX, the flags parameter is an int.
constexpr int kAbsoluteTime = static_cast<int>(TIMER_ABSTIME);

int64_t toNs(const timespec& t) { return static_cast<int64_t>(t.tv_sec) * kNsPerS + t.tv_nsec; }

timespec fromNs(int64_t ns) {
    timespec t{};
    t.tv_sec = static_cast<time_t>(ns / kNsPerS);
    t.tv_nsec = static_cast<long>(ns % kNsPerS);
    return t;
}

int64_t nowNs() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return toNs(t);
}

// Busy work of about workUs microseconds (reads the clock until the time has passed).
void busyWork(int64_t workUs) {
    const int64_t endNs = nowNs() + workUs * kNsPerUs;
    while (nowNs() < endNs) {
    }
}

int64_t percentile(const std::vector<int64_t>& sortedNs, double fraction) {
    const size_t index = static_cast<size_t>(fraction * static_cast<double>(sortedNs.size() - 1));
    return sortedNs[index];
}

size_t countAbove(const std::vector<int64_t>& sortedNs, int64_t limitNs) {
    return static_cast<size_t>(sortedNs.end() - std::upper_bound(sortedNs.begin(), sortedNs.end(), limitNs));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: jitter <period_us> <seconds> <priority> <label> [work_us]\n");
        return 2;
    }
    const int64_t periodUs = std::atoll(argv[1]);
    const int64_t seconds = std::atoll(argv[2]);
    const int priority = std::atoi(argv[3]);
    const char* label = argv[4];
    const int64_t workUs = argc > 5 ? std::atoll(argv[5]) : 0;
    if (periodUs <= 0 || seconds <= 1 || priority < 1 || workUs < 0 || workUs >= periodUs) {
        std::fprintf(stderr, "jitter: bad argument\n");
        return 2;
    }

    sched_param param{};
    param.sched_priority = priority;
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) != 0) {
        std::fprintf(stderr, "jitter: cannot set priority %d\n", priority);
        return 1;
    }
    timespec resolution{};
    clock_getres(CLOCK_MONOTONIC, &resolution);

    const int64_t periodNs = periodUs * kNsPerUs;
    const int64_t warmupNs = kNsPerS;
    const size_t expected = static_cast<size_t>(seconds * kNsPerS / periodNs);
    std::vector<int64_t> latenessNs;
    latenessNs.reserve(expected);

    const int64_t startNs = nowNs() + 10 * periodNs;
    int64_t targetNs = startNs;
    const int64_t endNs = startNs + warmupNs + seconds * kNsPerS;
    while (targetNs < endNs) {
        const timespec target = fromNs(targetNs);
        if (clock_nanosleep(CLOCK_MONOTONIC, kAbsoluteTime, &target, nullptr) != 0) continue;  // interrupted: sleep again
        const int64_t lateNs = nowNs() - targetNs;
        if (targetNs >= startNs + warmupNs) latenessNs.push_back(lateNs);
        if (workUs > 0) busyWork(workUs);
        targetNs += periodNs;
    }

    std::sort(latenessNs.begin(), latenessNs.end());
    int64_t sumNs = 0;
    for (const int64_t v : latenessNs) sumNs += v;
    const double meanUs = static_cast<double>(sumNs) / static_cast<double>(latenessNs.size()) / 1000.0;
    auto us = [](int64_t ns) { return static_cast<double>(ns) / 1000.0; };
    std::printf("%s period=%lldus prio=%d work=%lldus res=%ldns n=%zu | late us: min %.1f mean %.1f p50 %.1f p99 %.1f p99.9 %.1f max %.1f"
                " | over 100us %zu, 500us %zu, 1ms %zu, 5ms %zu\n",
                label, static_cast<long long>(periodUs), priority, static_cast<long long>(workUs),
                resolution.tv_nsec, latenessNs.size(), us(latenessNs.front()), meanUs,
                us(percentile(latenessNs, 0.5)), us(percentile(latenessNs, 0.99)), us(percentile(latenessNs, 0.999)),
                us(latenessNs.back()), countAbove(latenessNs, 100 * kNsPerUs), countAbove(latenessNs, 500 * kNsPerUs),
                countAbove(latenessNs, 1000 * kNsPerUs), countAbove(latenessNs, 5000 * kNsPerUs));
    return 0;
}
