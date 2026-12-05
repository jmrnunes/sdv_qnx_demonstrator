/* What the driver is to be told, from what the safety core publishes (docs/architecture/driver_warnings.md; C++17, no operating system calls, so the laptop test
 * uses it). Two programs follow the same rules, each with an object of its own: the cluster for its telltales (live_source.cpp) and the warning player for its
 * sounds (warning_player.cpp). Their blinks and beeps fall together because both are timed from the host's monotonic clock, with no message between them.
 *
 * A reader only: nothing here goes back to the core or to the vehicle. */
#ifndef SDV_HOST_DRIVER_WARNINGS_HPP
#define SDV_HOST_DRIVER_WARNINGS_HPP
#include <cstdint>

#include "../../safety_core/vehicle_state.hpp"

namespace sdv::host {

constexpr double kStaleAfterMs = 1000.0;            // a state older than this (host clock) is not current

/* Bits of the vehicle's warnings byte (its drive data) about its pack. */
constexpr uint8_t kVehicleBatteryLow = 0x08U;
constexpr uint8_t kVehiclePowerLimited = 0x10U;
constexpr uint8_t kVehicleNoDrive = 0x20U;

constexpr float kStandingKmh = 0.5F;                // below this the vehicle stands ...
constexpr uint64_t kStandingAfterMs = 2000U;        // ... and after this long of it the braking warnings stop, even if the brake is still on
constexpr uint64_t kFailureToldAfterMs = 1000U;     // a function unable to act for this long is told by a tone (its telltale lights at once)
constexpr uint64_t kFailureGoneAfterMs = 1000U;     // able to act for this long before it counts as gone: a flicker is one failure

constexpr uint64_t kWarnBeepPeriodMs = 2000U;       // about to brake
constexpr uint64_t kBrakeBeepPeriodMs = 1000U;      // braking
constexpr uint64_t kWarnLampHalfMs = 500U;          // the emergency braking telltale: lit this long, then dark this long
constexpr uint64_t kBrakeLampHalfMs = 250U;
constexpr uint64_t kStabilityLampHalfMs = 250U;     // the stability control's telltale while it acts

/* What the rules look at, taken from the shared region. */
struct WarningInput {
    bool linkOk = false;                  // the vehicle's data are current
    bool haveReport = false;              // the core's report of its safety functions is current
    sdv::core::AssistReport report{};
    float speedKmh = 0.0F;                // 0 without current data
    bool batteryLow = false;              // the vehicle says its pack is low
};

WarningInput readWarningInput(const sdv::core::Region& region, uint64_t nowMs) noexcept;

/* A safety function's telltale. */
enum class Lamp : std::uint8_t {
    Off,
    AboutToBrake,   // emergency braking: blinks slowly
    Acting,         // emergency braking braking, or the stability control correcting: blinks fast
    Failed,         // cannot act: steady, and it wins over a blink
};

enum class Beeps : std::uint8_t { None, AboutToBrake, Braking };

/* A tone that sounds once. */
enum class Tone : std::uint8_t {
    None,
    Failure,    // falling: a function can no longer act, or the vehicle's pack is low
    Recovery,   // rising: the last such failure is gone
};

struct Warnings {
    Lamp emergency = Lamp::Off;
    Lamp stability = Lamp::Off;
    Beeps beeps = Beeps::None;
    Tone tone = Tone::None;   // due now; reported by one step only
    bool dataLost = false;    // the vehicle's data were there and are not
};

/* True while a blinking telltale is lit at `nowMs`. A failed one is always lit, an off one never. */
bool emergencyLampLit(Lamp lamp, uint64_t nowMs) noexcept;
bool stabilityLampLit(Lamp lamp, uint64_t nowMs) noexcept;

class DriverWarnings {
public:
    Warnings step(const WarningInput& input, uint64_t nowMs) noexcept;

private:
    /* One function's failure, followed so that a tone is due only when it has lasted, and gone only when it has stayed away. */
    struct Failure {
        bool told = false;
        uint64_t sinceMs = 0U;        // when it began; 0: not failing
        uint64_t absentSinceMs = 0U;  // for a told one: since when it has been away; 0: present

        /* True once, when the failure is first to be told. */
        bool follow(bool failing, uint64_t nowMs) noexcept;
    };

    bool seenVehicle_ = false;
    uint64_t standingSinceMs_ = 0U;   // 0: moving
    Failure emergency_{};
    Failure stability_{};
    Failure battery_{};          // a low pack: told as a failure is, and never as gone
};

}  // namespace sdv::host
#endif
