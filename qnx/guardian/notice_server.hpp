/* The partition guardian's side of its notices (guardian_notice.hpp), QNX only. A thread of its own attaches the name and receives: connections, the
 * subscribe message, disconnections. The guardian's loop calls notify() as it acts; that delivers the event of every subscriber without waiting for any. */
#ifndef SDV_GUARDIAN_NOTICE_SERVER_HPP
#define SDV_GUARDIAN_NOTICE_SERVER_HPP
#include <sys/dispatch.h>
#include <sys/siginfo.h>

#include <array>
#include <cstddef>
#include <mutex>

#include "guardian_notice.hpp"

namespace sdv::guardian {

class NoticeServer {
public:
    /* Attaches the name and starts the receiving thread; false (errno set) if either fails, and the guardian goes on without notices. */
    bool start() noexcept;
    /* Delivers `notice` to every subscriber; one that has gone is forgotten. Never blocks on a subscriber. Returns how many were told. */
    std::size_t notify(const Notice& notice) noexcept;

private:
    struct Subscriber {
        bool used = false;
        rcvid_t rcvid = 0;   // of its last subscribe message: delivering to it reaches its connection
        int scoid = 0;    // its connection, to replace or forget it
        struct sigevent event{};
    };
    static constexpr std::size_t kMaxSubscribers = 4U;

    static void* run(void* self) noexcept;
    void receive() noexcept;
    void subscribe(rcvid_t rcvid, int scoid, const struct sigevent& event) noexcept;
    void forget(int scoid) noexcept;

    name_attach_t* attach_ = nullptr;
    std::mutex lock_;
    std::array<Subscriber, kMaxSubscribers> subscribers_{};
};

}  // namespace sdv::guardian
#endif
