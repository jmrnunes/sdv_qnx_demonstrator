/* The one message a subscriber sends the partition guardian (guardian_notice.hpp), QNX only: its pulse event, registered with MsgRegisterEvent on its
 * connection to the guardian and made updateable, so that the guardian can put each notice in its value. The guardian replies with no data. Sending it again
 * on the same connection replaces the earlier event; a subscriber sends it every few seconds, which also tells it that the guardian is still there. */
#ifndef SDV_GUARDIAN_NOTICE_MESSAGE_HPP
#define SDV_GUARDIAN_NOTICE_MESSAGE_HPP
#include <sys/siginfo.h>

#include <cstdint>

#include "guardian_notice.hpp"

namespace sdv::guardian {

struct SubscribeMessage {
    uint16_t type = kSubscribeType;
    uint16_t unused = 0U;
    struct sigevent event{};
};

}  // namespace sdv::guardian
#endif
