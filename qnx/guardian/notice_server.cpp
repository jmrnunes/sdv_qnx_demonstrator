/* The partition guardian's side of its notices (notice_server.hpp). The receive loop is the usual one of a name_attach server: a connection is accepted,
 * the operating system's other messages are refused, a disconnection forgets the subscriber. */
#include "notice_server.hpp"

#include <errno.h>
#include <pthread.h>
#include <sys/iomsg.h>
#include <sys/neutrino.h>

#include <cstdint>

#include "notice_message.hpp"

namespace sdv::guardian {

bool NoticeServer::start() noexcept
{
    attach_ = name_attach(nullptr, kNoticeName, 0);
    if (attach_ == nullptr) {
        return false;
    }
    pthread_t thread{};
    const int failed = pthread_create(&thread, nullptr, &NoticeServer::run, this);   // the guardian's priority, inherited
    if (failed != 0) {
        name_detach(attach_, 0);
        attach_ = nullptr;
        errno = failed;
        return false;
    }
    pthread_setname_np(thread, "notices");
    return true;
}

std::size_t NoticeServer::notify(const Notice& notice) noexcept
{
    const std::lock_guard<std::mutex> hold(lock_);
    std::size_t told = 0U;
    for (Subscriber& subscriber : subscribers_) {
        if (!subscriber.used) {
            continue;
        }
        subscriber.event.sigev_value.sival_int = packNotice(notice);   // the event was made updateable by the subscriber
        if (MsgDeliverEvent(subscriber.rcvid, &subscriber.event) == -1) {
            subscriber.used = false;   // gone, or its event refused: it subscribes again if it is still there
        } else {
            ++told;
        }
    }
    return told;
}

void* NoticeServer::run(void* self) noexcept
{
    static_cast<NoticeServer*>(self)->receive();
    return nullptr;
}

void NoticeServer::receive() noexcept
{
    union {
        struct _pulse pulse;
        uint16_t type;
        SubscribeMessage subscribe;
    } message{};
    for (;;) {
        struct _msg_info info{};
        const rcvid_t rcvid = MsgReceive(attach_->chid, &message, sizeof(message), &info);
        if (rcvid == -1) {
            continue;   // an interrupted receive; the channel stays
        }
        if (rcvid == 0) {
            if (message.pulse.code == _PULSE_CODE_DISCONNECT) {
                forget(message.pulse.scoid);
                ConnectDetach(message.pulse.scoid);
            }
            continue;
        }
        if (message.type == _IO_CONNECT) {
            MsgReply(rcvid, EOK, nullptr, 0);
        } else if ((message.type == kSubscribeType) && (static_cast<std::size_t>(info.msglen) >= sizeof(SubscribeMessage))) {
            subscribe(rcvid, info.scoid, message.subscribe.event);
            MsgReply(rcvid, EOK, nullptr, 0);
        } else {
            MsgError(rcvid, ENOSYS);
        }
    }
}

void NoticeServer::subscribe(rcvid_t rcvid, int scoid, const struct sigevent& event) noexcept
{
    const std::lock_guard<std::mutex> hold(lock_);
    Subscriber* free = nullptr;
    for (Subscriber& subscriber : subscribers_) {
        if (subscriber.used && (subscriber.scoid == scoid)) {   // the same connection again: its newest event replaces the old
            free = &subscriber;
            break;
        }
        if (!subscriber.used && (free == nullptr)) {
            free = &subscriber;
        }
    }
    if (free != nullptr) {   // with every place taken the newcomer is not told; kMaxSubscribers is well above the one subscriber there is
        free->used = true;
        free->rcvid = rcvid;
        free->scoid = scoid;
        free->event = event;
    }
}

void NoticeServer::forget(int scoid) noexcept
{
    const std::lock_guard<std::mutex> hold(lock_);
    for (Subscriber& subscriber : subscribers_) {
        if (subscriber.used && (subscriber.scoid == scoid)) {
            subscriber.used = false;
        }
    }
}

}  // namespace sdv::guardian
