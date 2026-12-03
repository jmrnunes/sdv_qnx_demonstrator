#include "vehicle_reader.hpp"

#include <atomic>

namespace sdv::ui {

namespace {

constexpr double kCmPerS2PerG = 980.665;

}  // namespace

VehicleReader::VehicleReader(shm_vehicle& region) noexcept : region_(region)
{
    last_.source = AttitudeSource::NoData;
    region_.magic = SHM_VEHICLE_MAGIC;
}

AttitudeData VehicleReader::read(double now) noexcept
{
    const std::uint32_t before = region_.sequence;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    const std::uint32_t beat = region_.beat;
    const std::uint32_t valid = region_.valid;
    const std::int32_t pitch = region_.pitch_deci_deg;
    const std::int32_t roll = region_.roll_deci_deg;
    const std::int32_t x = region_.accel_x_cm_s2;
    const std::int32_t y = region_.accel_y_cm_s2;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    if (((before & 1U) == 0U) && (region_.sequence == before) && (beat != beat_)) {   // a whole update, and a new one
        beat_ = beat;
        beatAt_ = now;
        heard_ = true;
        last_ = AttitudeData{};
        last_.source = (valid != 0U) ? AttitudeSource::Vehicle : AttitudeSource::NoData;
        if (valid != 0U) {
            last_.pitch = static_cast<double>(pitch) / 10.0;
            last_.roll = static_cast<double>(roll) / 10.0;
            last_.longitudinal = static_cast<double>(x) / kCmPerS2PerG;
            last_.lateral = -static_cast<double>(y) / kCmPerS2PerG;   // the screen counts to the right, the vehicle's y to the left
        }
    }
    if (!heard_ || ((now - beatAt_) > kSilentS)) {
        AttitudeData none;
        none.source = AttitudeSource::NoData;
        return none;
    }
    return last_;
}

}  // namespace sdv::ui
