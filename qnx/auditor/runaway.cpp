#include "runaway.hpp"

#include <csignal>
#include <ctime>
#include <pthread.h>

#include <array>
#include <cstddef>

namespace sdv::auditor {

namespace {

volatile std::sig_atomic_t requested = 0;

extern "C" void onRequest(int)
{
    requested = 1;
}

uint64_t nowMs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000U) + (static_cast<uint64_t>(now.tv_nsec) / 1000000U);
}

void* spin(void* untilMs)
{
    const uint64_t end = *static_cast<const uint64_t*>(untilMs);
    while (nowMs() < end) {
    }
    return nullptr;
}

}  // namespace

bool armRunaway() noexcept
{
    struct sigaction action {};
    action.sa_handler = onRequest;
    sigemptyset(&action.sa_mask);
    return sigaction(SIGUSR1, &action, nullptr) == 0;
}

bool runawayRequested() noexcept
{
    const bool was = requested != 0;
    requested = 0;
    return was;
}

void runAway() noexcept
{
    uint64_t end = nowMs() + kRunawayMs;
    std::array<pthread_t, 3> others{};
    std::array<bool, 3> started{};
    for (size_t k = 0U; k < others.size(); ++k) {
        started[k] = pthread_create(&others[k], nullptr, spin, &end) == 0;   // priority and processor lock are inherited
    }
    spin(&end);
    for (size_t k = 0U; k < others.size(); ++k) {
        if (started[k]) {
            pthread_join(others[k], nullptr);
        }
    }
}

}  // namespace sdv::auditor
