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
    CruiseData cruise;
    cruise.current = region_.drive_valid != 0U;
    cruise.speedKmh = region_.speed_kmh;
    cruise.active = region_.cruise_active != 0U;
    cruise.setKmh = region_.cruise_set_kmh;
    cruise.targetKmh = region_.cruise_target_kmh;
    cruise.flags = region_.cruise_flags;
    cruise.why = region_.cruise_why;
    cruise.events = region_.cruise_events;
    RearData rear;
    rear.gear = region_.gear;
    rear.frontDeciDeg = region_.front_deci_deg;
    rear.motionCounter = region_.motion_counter;
    rear.current = rear.motionCounter != 0U;
    rear.speedCurrent = cruise.current;
    rear.speedKmh = cruise.speedKmh;
    rear.applying = region_.rear_applying != 0U;
    rear.appliedDeciDeg = region_.rear_applied_deci_deg;
    rear.ageMs = region_.rear_age_ms;
    const bool lightsValid = region_.lights_valid != 0U;
    const std::uint32_t lights = region_.lights;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    if (((before & 1U) == 0U) && (region_.sequence == before) && (beat != beat_)) {   // a whole update, and a new one
        beat_ = beat;
        beatAt_ = now;
        heard_ = true;
        cruise_ = cruise;
        rear_ = rear;
        lights_ = lightsValid;
        lightsBits_ = lights;
        last_ = AttitudeData{};
        last_.source = (valid != 0U) ? AttitudeSource::Vehicle : AttitudeSource::NoData;
        if (valid != 0U) {
            last_.pitch = static_cast<double>(pitch) / 10.0;
            last_.roll = static_cast<double>(roll) / 10.0;
            last_.longitudinal = static_cast<double>(x) / kCmPerS2PerG;
            last_.lateral = -static_cast<double>(y) / kCmPerS2PerG;   // the screen counts to the right, the vehicle's y to the left
        }
    }
    cruiseNow_ = cruise_;
    rearNow_ = rear_;
    lightsNow_ = lights_;
    if (!heard_ || ((now - beatAt_) > kSilentS)) {
        cruiseNow_ = CruiseData{};
        rearNow_ = RearData{};
        lightsNow_ = false;
        AttitudeData none;
        none.source = AttitudeSource::NoData;
        return none;
    }
    return last_;
}

}  // namespace sdv::ui
