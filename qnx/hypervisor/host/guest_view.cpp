#include "guest_view.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>

#include "../../safety_core/control_logic.hpp"
#include "calibration_values.hpp"

namespace sdv::host {

int8_t commandedSteeringPct(const sdv::core::RemoteDemands& remote) noexcept
{
    const int steering = std::clamp(static_cast<int>(remote.steeringPct), -100, 100);
    const int trim = std::clamp(static_cast<int>(remote.trimPct), -100, 100);
    return static_cast<int8_t>(std::clamp(steering + ((trim * sdv::core::kTrimAuthorityPct) / 100), -100, 100));
}

int16_t frontDeciDeg(int8_t steeringPct) noexcept
{
    const auto& table = sdv::calibration::kSteeringWheelTable;
    const float command = static_cast<float>(steeringPct);
    float angleDeg = table.back().angleDeg;
    for (std::size_t k = 1U; k < table.size(); ++k) {
        if (command <= table[k].wheelPct) {
            const float share = (command - table[k - 1U].wheelPct) / (table[k].wheelPct - table[k - 1U].wheelPct);
            angleDeg = table[k - 1U].angleDeg + (share * (table[k].angleDeg - table[k - 1U].angleDeg));
            break;
        }
    }
    return static_cast<int16_t>(std::lround(angleDeg * 10.0F));
}

void updateGuestView(const sdv::core::Region* core, uint64_t nowMs, shm_vehicle& view) noexcept
{
    sdv::core::MotionState motion;
    uint64_t atMs = 0U;
    const bool current = (core != nullptr) && sdv::core::readConsistent(core->motion, motion, atMs) && (nowMs >= atMs) && ((nowMs - atMs) <= kViewStaleMs) &&
                         ((motion.validity & sdv::core::kMotionAccelValid) != 0U);
    sdv::core::VehicleState vehicle;
    sdv::core::CruiseReport cruise;
    uint64_t vehicleAtMs = 0U;
    uint64_t cruiseAtMs = 0U;
    const bool driving = (core != nullptr) && sdv::core::readConsistent(core->vehicle, vehicle, vehicleAtMs) && (nowMs >= vehicleAtMs) && ((nowMs - vehicleAtMs) <= kViewStaleMs) &&
                         sdv::core::readConsistent(core->cruise, cruise, cruiseAtMs) && (nowMs >= cruiseAtMs) && ((nowMs - cruiseAtMs) <= kViewStaleMs);
    if (!driving) {
        cruise = sdv::core::CruiseReport{};
    }
    sdv::core::DriveState drive;
    uint64_t driveAtMs = 0U;
    const bool geared = (core != nullptr) && sdv::core::readConsistent(core->drive, drive, driveAtMs) && (nowMs >= driveAtMs) && ((nowMs - driveAtMs) <= kViewStaleMs);
    sdv::core::RemoteDemands remote;
    uint64_t remoteAtMs = 0U;
    // the remote's demand is current, and so is a motion sample, which the core's measure of the round trip pairs the rear angle with
    const bool steering = current && (core != nullptr) && sdv::core::readConsistent(core->remote, remote, remoteAtMs) && (nowMs >= remoteAtMs) &&
                          ((nowMs - remoteAtMs) <= kViewStaleMs);
    sdv::core::RearSteerReport rear;
    uint64_t rearAtMs = 0U;
    if ((core == nullptr) || !sdv::core::readConsistent(core->rear, rear, rearAtMs) || (nowMs < rearAtMs) || ((nowMs - rearAtMs) > kViewStaleMs)) {
        rear = sdv::core::RearSteerReport{};
    }
    sdv::core::LightsReport lights;
    uint64_t lightsAtMs = 0U;
    const bool lit = (core != nullptr) && sdv::core::readConsistent(core->lights, lights, lightsAtMs) && (nowMs >= lightsAtMs) && ((nowMs - lightsAtMs) <= kViewStaleMs);
    const uint32_t sequence = view.sequence | 1U;   // odd from here: also if a writer before this one was ended halfway
    view.sequence = sequence;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    view.valid = current ? 1U : 0U;
    view.pitch_deci_deg = current ? motion.pitchDeciDeg : 0;
    view.roll_deci_deg = current ? motion.rollDeciDeg : 0;
    view.accel_x_cm_s2 = current ? motion.accelCmPerS2[0] : 0;
    view.accel_y_cm_s2 = current ? motion.accelCmPerS2[1] : 0;
    view.drive_valid = driving ? 1U : 0U;
    view.speed_kmh = driving ? ((static_cast<uint32_t>(vehicle.speedMmPerS) * 36U) + 5000U) / 10000U : 0U;
    view.cruise_active = cruise.active;
    view.cruise_set_kmh = cruise.setKmh;
    view.cruise_target_kmh = cruise.targetKmh;
    view.cruise_flags = cruise.flags;
    view.cruise_why = static_cast<uint32_t>(cruise.why);
    view.cruise_events = cruise.events;
    view.gear = geared ? drive.gear : 0U;
    view.front_deci_deg = steering ? frontDeciDeg(commandedSteeringPct(remote)) : 0;
    view.motion_counter = steering ? motion.counter : 0U;
    view.rear_applying = rear.applying;
    view.rear_applied_deci_deg = rear.appliedDeciDeg;
    view.rear_age_ms = rear.ageLastMs;
    view.lights_valid = lit ? 1U : 0U;
    view.lights = lit ? lights.lights : 0U;
    view.beat = view.beat + 1U;
    std::atomic_thread_fence(std::memory_order_seq_cst);
    view.sequence = sequence + 1U;
}

}  // namespace sdv::host
