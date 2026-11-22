// hog: uses one CPU completely for a given number of seconds, then exits by itself. Load for the timing measurements
// (see jitter.cpp): it stands for non-safety work that competes for the processor. Usage: hog <seconds>
#include <time.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv) {
    if (argc < 2 || std::atoi(argv[1]) <= 0) {
        std::fprintf(stderr, "usage: hog <seconds>\n");
        return 2;
    }
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    const int64_t endS = static_cast<int64_t>(now.tv_sec) + std::atoi(argv[1]);
    volatile uint64_t sink = 0;
    for (;;) {
        for (int i = 0; i < 100000; ++i) sink = sink + 1;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (static_cast<int64_t>(now.tv_sec) >= endS) break;
    }
    return 0;
}
