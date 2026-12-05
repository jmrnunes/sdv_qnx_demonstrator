/* See driver_warnings.hpp. */
#include "driver_warnings.hpp"

namespace sdv::host {

namespace {

bool current(uint64_t publishedAtMs, uint64_t nowMs) noexcept
{
    return (nowMs >= publishedAtMs) && (static_cast<double>(nowMs - publishedAtMs) <= kStaleAfterMs);
}

bool blinkLit(uint64_t halfMs, uint64_t nowMs) noexcept
{
    return (nowMs % (2U * halfMs)) < halfMs;
}

}  // namespace

WarningInput readWarningInput(const sdv::core::Region& region, uint64_t nowMs) noexcept
{
    sdv::core::VehicleState vehicle;
    sdv::core::DriveState drive;
    uint64_t vehicleAtMs = 0U;
    uint64_t driveAtMs = 0U;
    uint64_t reportAtMs = 0U;
    WarningInput in;
    const bool haveVehicle = sdv::core::readConsistent(region.vehicle, vehicle, vehicleAtMs) && current(vehicleAtMs, nowMs);
    const bool haveDrive = sdv::core::readConsistent(region.drive, drive, driveAtMs) && current(driveAtMs, nowMs);
    in.linkOk = haveVehicle && haveDrive;
    in.haveReport = sdv::core::readConsistent(region.assist, in.report, reportAtMs) && current(reportAtMs, nowMs);
    in.speedKmh = haveVehicle ? (static_cast<float>(vehicle.speedMmPerS) * 0.0036F) : 0.0F;
    in.batteryLow = in.linkOk && ((drive.warnings & kVehicleBatteryLow) != 0U);
    return in;
}

bool emergencyLampLit(Lamp lamp, uint64_t nowMs) noexcept
{
    switch (lamp) {
        case Lamp::AboutToBrake:
            return blinkLit(kWarnLampHalfMs, nowMs);
        case Lamp::Acting:
            return blinkLit(kBrakeLampHalfMs, nowMs);
        case Lamp::Failed:
            return true;
        case Lamp::Off:
            break;
    }
    return false;
}

bool stabilityLampLit(Lamp lamp, uint64_t nowMs) noexcept
{
    return (lamp == Lamp::Failed) || ((lamp != Lamp::Off) && blinkLit(kStabilityLampHalfMs, nowMs));
}

bool DriverWarnings::Failure::follow(bool failing, uint64_t nowMs) noexcept
{
    if (failing) {
        absentSinceMs = 0U;
        sinceMs = (sinceMs == 0U) ? nowMs : sinceMs;
        if (!told && ((nowMs - sinceMs) >= kFailureToldAfterMs)) {
            told = true;
            return true;
        }
        return false;
    }
    if (!told) {
        sinceMs = 0U;
        return false;
    }
    absentSinceMs = (absentSinceMs == 0U) ? nowMs : absentSinceMs;
    if ((nowMs - absentSinceMs) >= kFailureGoneAfterMs) {
        *this = Failure{};
    }
    return false;
}

Warnings DriverWarnings::step(const WarningInput& input, uint64_t nowMs) noexcept
{
    Warnings out;
    seenVehicle_ = seenVehicle_ || input.linkOk;
    out.dataLost = seenVehicle_ && !input.linkOk;
    if (input.linkOk && battery_.follow(input.batteryLow, nowMs)) {   // kept over a loss of the link, so that the same low pack is not told again
        out.tone = Tone::Failure;
    }
    if (!input.linkOk || !input.haveReport) {   // nothing current: nothing is claimed, and what was told is forgotten without a tone
        standingSinceMs_ = 0U;
        emergency_ = Failure{};
        stability_ = Failure{};
        return out;
    }
    const sdv::core::AssistReport& report = input.report;
    if (input.speedKmh >= kStandingKmh) {
        standingSinceMs_ = 0U;
    } else if (standingSinceMs_ == 0U) {
        standingSinceMs_ = nowMs;
    }
    const bool stood = (standingSinceMs_ != 0U) && ((nowMs - standingSinceMs_) > kStandingAfterMs);
    const bool braking = !stood && (report.emergencyBraking != 0U);
    const bool aboutTo = !stood && !braking && (report.emergencyWarning != 0U);
    const bool emergencyFails = report.emergencyUnavailable != 0U;
    const bool stabilityFails = report.stabilityUnavailable != 0U;

    out.beeps = braking ? Beeps::Braking : (aboutTo ? Beeps::AboutToBrake : Beeps::None);
    if (emergencyFails) {
        out.emergency = Lamp::Failed;
    } else if (braking || aboutTo) {
        out.emergency = braking ? Lamp::Acting : Lamp::AboutToBrake;
    }
    if (stabilityFails) {
        out.stability = Lamp::Failed;
    } else if (report.stabilityActing != 0U) {
        out.stability = Lamp::Acting;
    }

    const bool toldBefore = emergency_.told || stability_.told;
    const bool emergencyNews = emergency_.follow(emergencyFails, nowMs);
    const bool stabilityNews = stability_.follow(stabilityFails, nowMs);
    if (emergencyNews || stabilityNews) {
        out.tone = Tone::Failure;   // one tone, also for two that begin together
    } else if (toldBefore && !emergency_.told && !stability_.told) {
        out.tone = Tone::Recovery;
    }
    return out;
}

}  // namespace sdv::host
