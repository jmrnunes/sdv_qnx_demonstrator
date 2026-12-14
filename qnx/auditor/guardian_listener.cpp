/* The auditor's subscription to the partition guardian's notices (guardian_listener.hpp). */
#include "guardian_listener.hpp"

#include <errno.h>
#include <pthread.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

#include "../guardian/notice_message.hpp"

namespace sdv::auditor {

namespace {

constexpr uint64_t kSendLimitNs = 1000000000U;     // a guardian that does not answer the subscribe message within this is taken as gone
constexpr uint64_t kResubscribeNs = 5000000000U;   // how often the subscription is renewed, which also checks that the guardian is there
constexpr unsigned kRetrySeconds = 1U;             // between attempts to open the guardian's name

uint64_t monotonicNs() noexcept
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (static_cast<uint64_t>(now.tv_sec) * 1000000000U) + static_cast<uint64_t>(now.tv_nsec);
}

}  // namespace

bool GuardianListener::start() noexcept
{
    channel_ = ChannelCreate(_NTO_CHF_PRIVATE);   // only this process connects to it: no privilege needed
    if (channel_ == -1) {
        return false;
    }
    selfConnection_ = ConnectAttach(0, 0, channel_, _NTO_SIDE_CHANNEL, 0);
    if (selfConnection_ == -1) {
        return false;
    }
    pthread_t thread{};
    const int failed = pthread_create(&thread, nullptr, &GuardianListener::run, this);   // the auditor's priority, inherited
    if (failed != 0) {
        errno = failed;
        return false;
    }
    pthread_setname_np(thread, "guardian");
    return true;
}

void* GuardianListener::run(void* self) noexcept
{
    static_cast<GuardianListener*>(self)->listen();
    return nullptr;
}

void GuardianListener::listen() noexcept
{
    for (;;) {
        const int guardian = name_open(sdv::guardian::kNoticeName, 0);
        if (guardian == -1) {
            sleep(kRetrySeconds);
            continue;
        }
        sdv::guardian::SubscribeMessage message;
        SIGEV_PULSE_INIT(&message.event, selfConnection_, SIGEV_PULSE_PRIO_INHERIT, sdv::guardian::kNoticePulseCode, 0);
        SIGEV_MAKE_UPDATEABLE(&message.event);   // the guardian puts each notice in its value
        if (MsgRegisterEvent(&message.event, guardian) != -1) {
            for (;;) {
                uint64_t limit = kSendLimitNs;
                TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY, nullptr, &limit, nullptr);
                if (MsgSend(guardian, &message, sizeof(message), nullptr, 0) == -1) {
                    break;
                }
                subscribed_.store(true, std::memory_order_relaxed);
                receiveFor(kResubscribeNs);
            }
            MsgUnregisterEvent(&message.event);
        }
        subscribed_.store(false, std::memory_order_relaxed);
        name_close(guardian);
        sleep(kRetrySeconds);
    }
}

void GuardianListener::receiveFor(uint64_t nanoseconds) noexcept
{
    const uint64_t endNs = monotonicNs() + nanoseconds;
    for (;;) {   // until the time is up and nothing is queued: pulses that waited while this thread could not run are all read
        const uint64_t nowNs = monotonicNs();
        uint64_t remaining = (nowNs < endNs) ? (endNs - nowNs) : 0U;
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, nullptr, &remaining, nullptr);
        struct _pulse pulse{};
        if (MsgReceivePulse(channel_, &pulse, sizeof(pulse), nullptr) == -1) {
            if ((errno == ETIMEDOUT) && (monotonicNs() >= endNs)) {
                return;
            }
            continue;   // an interruption, or a timeout before the end
        }
        if (pulse.code == sdv::guardian::kNoticePulseCode) {
            newest_.store(pulse.value.sival_int, std::memory_order_relaxed);
            count_.fetch_add(1U, std::memory_order_release);
        }
    }
}

}  // namespace sdv::auditor
