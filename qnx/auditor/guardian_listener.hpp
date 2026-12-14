/* The auditor's subscription to the partition guardian's notices (qnx/guardian/guardian_notice.hpp), QNX only. A thread of its own opens the guardian's
 * name, registers a pulse event on a private channel and subscribes, then receives the pulses; it subscribes again every few seconds, and connects again if
 * the guardian has gone. The auditor's loop only reads what the thread keeps, so it never waits for the guardian. The thread needs no privilege: the
 * auditor runs as an ordinary user. */
#ifndef SDV_AUDITOR_GUARDIAN_LISTENER_HPP
#define SDV_AUDITOR_GUARDIAN_LISTENER_HPP
#include <atomic>
#include <cstdint>

namespace sdv::auditor {

class GuardianListener {
public:
    /* Starts the thread; false (errno set) if it cannot, and the auditor goes on with the guardian's region only. */
    bool start() noexcept;
    /* How many notices have arrived since the start; the newest one's value (guardian_notice.hpp, unpackNotice). */
    uint32_t count() const noexcept { return count_.load(std::memory_order_acquire); }
    int32_t newest() const noexcept { return newest_.load(std::memory_order_relaxed); }
    /* True while subscribed. */
    bool subscribed() const noexcept { return subscribed_.load(std::memory_order_relaxed); }

private:
    static void* run(void* self) noexcept;
    void listen() noexcept;
    void receiveFor(uint64_t nanoseconds) noexcept;

    int channel_ = -1;
    int selfConnection_ = -1;   // the pulse event is delivered through it, to the private channel
    std::atomic<uint32_t> count_{0U};
    std::atomic<int32_t> newest_{0};
    std::atomic<bool> subscribed_{false};
};

}  // namespace sdv::auditor
#endif
