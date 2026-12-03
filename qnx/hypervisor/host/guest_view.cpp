#include "guest_view.hpp"

#include <atomic>

namespace sdv::host {

void updateGuestView(const sdv::core::Region* core, uint64_t nowMs, shm_vehicle& view) noexcept
{
    sdv::core::MotionState motion;
    uint64_t atMs = 0U;
    const bool current = (core != nullptr) && sdv::core::readConsistent(core->motion, motion, atMs) && (nowMs >= atMs) && ((nowMs - atMs) <= kViewStaleMs) &&
                         ((motion.validity & sdv::core::kMotionAccelValid) != 0U);
    const uint32_t sequence = view.sequence | 1U;   // odd from here: also if a writer before this one was ended halfway
    view.sequence = sequence;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    view.valid = current ? 1U : 0U;
    view.pitch_deci_deg = current ? motion.pitchDeciDeg : 0;
    view.roll_deci_deg = current ? motion.rollDeciDeg : 0;
    view.accel_x_cm_s2 = current ? motion.accelCmPerS2[0] : 0;
    view.accel_y_cm_s2 = current ? motion.accelCmPerS2[1] : 0;
    view.beat = view.beat + 1U;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    view.sequence = sequence + 1U;
}

}  // namespace sdv::host
