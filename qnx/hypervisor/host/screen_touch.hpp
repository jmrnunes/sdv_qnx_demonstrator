/* The touch events of a Screen context (C++17, docs/studies/S06, S12): waits for events and reports the touches. Used by the viewer, which forwards
 * them to the Linux guest, and by the touch probe. */
#ifndef SDV_HOST_SCREEN_TOUCH_HPP
#define SDV_HOST_SCREEN_TOUCH_HPP
#include <array>
#include <cstdint>

#include <screen/screen.h>

#include "../tests/shm_touch.h"

namespace sdv::host {

class ScreenTouch {
public:
    explicit ScreenTouch(screen_context_t context) noexcept : context_(context) { created_ = (screen_create_event(&event_) == 0); }
    ~ScreenTouch()
    {
        if (created_) {
            static_cast<void>(screen_destroy_event(event_));
        }
    }
    ScreenTouch(const ScreenTouch&) = delete;
    ScreenTouch& operator=(const ScreenTouch&) = delete;
    ScreenTouch(ScreenTouch&&) = delete;
    ScreenTouch& operator=(ScreenTouch&&) = delete;

    bool ok() const noexcept { return created_; }

    /* Waits up to 1 ms for an event (this is also the loop's idle wait). Returns true if there was an event; `state` is 0 if it was not a touch. */
    bool next(std::uint32_t& state, int& x, int& y) noexcept
    {
        if (screen_get_event(context_, event_, 1000000LL) != 0) {
            return false;
        }
        int type = 0;
        static_cast<void>(screen_get_event_property_iv(event_, SCREEN_PROPERTY_TYPE, &type));
        if (type == SCREEN_EVENT_NONE) {
            return false;
        }
        state = 0U;
        if (type == SCREEN_EVENT_MTOUCH_TOUCH) {
            state = TOUCH_DOWN;
        } else if (type == SCREEN_EVENT_MTOUCH_MOVE) {
            state = TOUCH_MOVE;
        } else if (type == SCREEN_EVENT_MTOUCH_RELEASE) {
            state = TOUCH_UP;
        } else {
            // not a touch: reported as state 0
        }
        std::array<int, 2> position{{0, 0}};
        static_cast<void>(screen_get_event_property_iv(event_, SCREEN_PROPERTY_POSITION, position.data()));
        x = position[0];
        y = position[1];
        return true;
    }

private:
    screen_context_t context_;
    screen_event_t event_{nullptr};
    bool created_{false};
};

}  // namespace sdv::host
#endif
