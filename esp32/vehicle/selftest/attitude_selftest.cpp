/* Native test of the attitude estimate (src/attitude.cpp) with made-up readings: a vehicle at rest, a tilt, a long corner, a long push, and the same driving backward. */
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "attitude.hpp"

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
    failures += ok ? 0 : 1;
}

constexpr float kG = 9.81F;
constexpr float kDeg = 57.29578F;
constexpr uint32_t kReadingMs = 30;     // the sensor is read this often
constexpr uint32_t kSpeedMs = 100;      // and a new speed comes this often

/* The sensor reads +1 g on an axis that points up: with the right side down the y axis (to the left) points up. Drives `seconds` of a vehicle that holds a yaw rate and a constant acceleration, from `startSpeed`, tilted by roll and pitch (radians, right side down and nose up), and feeds
 * the readings the sensor would give: gravity as the tilt turns it, plus the corner and the push. */
void drive(sdv::vehicle::Attitude& a, float seconds, float startSpeed, float accelMps2, float yawRate, float roll, float pitch)
{
    const uint32_t readings = static_cast<uint32_t>(seconds * 1000.0F) / kReadingMs;
    float speed = startSpeed;
    float speedForFrame = startSpeed;
    uint32_t speedAt = 0;
    for (uint32_t k = 0; k < readings; ++k) {
        const uint32_t now = k * kReadingMs;
        speed = startSpeed + (accelMps2 * static_cast<float>(now) / 1000.0F);
        if ((now - speedAt) >= kSpeedMs) {
            speedAt = now;
            speedForFrame = speed;
        }
        const float lateral = speed * yawRate / kG;       // toward the left
        const float along = accelMps2 / kG;
        const std::array<float, 3> reading{std::sin(pitch) + along, std::sin(roll) * std::cos(pitch) + lateral, std::cos(roll) * std::cos(pitch)};
        a.update(reading, yawRate, speedForFrame, speedAt + 1U);   // +1 so the first time is not zero
    }
}

}  // namespace

int main()
{
    {
        sdv::vehicle::Attitude a;
        drive(a, 5.0F, 0.0F, 0.0F, 0.0F, 0.0F, 0.0F);
        check((std::fabs(a.dynamicG()[0]) < 0.001F) && (std::fabs(a.dynamicG()[1]) < 0.001F) && (std::fabs(a.dynamicG()[2]) < 0.001F), "at rest: nothing is left of the reading");
        check((std::fabs(a.rollRad()) < 0.001F) && (std::fabs(a.pitchRad()) < 0.001F), "at rest: roll and pitch are zero");
    }
    {
        sdv::vehicle::Attitude a;
        drive(a, 4.0F, 0.0F, 0.0F, 0.0F, 5.0F / kDeg, -3.0F / kDeg);   // right side down by 5 degrees, nose down by 3
        check(std::fabs((a.rollRad() * kDeg) - 5.0F) < 0.2F, "a tilt: roll is 5 degrees, right side down positive");
        check(std::fabs((a.pitchRad() * kDeg) + 3.0F) < 0.2F, "a tilt: pitch is -3 degrees, nose up positive");
        check((std::fabs(a.dynamicG()[0]) < 0.002F) && (std::fabs(a.dynamicG()[1]) < 0.002F), "a tilt: it is not taken for an acceleration");
    }
    {
        sdv::vehicle::Attitude a;   // a long left corner: 0.5 m/s at 0.5 rad/s, 0.25 m/s2 sideways, for 10 s
        drive(a, 10.0F, 0.5F, 0.0F, 0.5F, 0.0F, 0.0F);
        check(std::fabs(a.rollRad() * kDeg) < 0.2F, "a long corner: no lean is read (corrected)");
        check(std::fabs(a.dynamicG()[1] - (0.25F / kG)) < 0.002F, "a long corner: the lateral acceleration is still there, 0.25 m/s2 to the left");
    }
    {
        sdv::vehicle::Attitude a;   // a long push: 0.2 m/s2 along, from 0.1 m/s, for 8 s
        drive(a, 8.0F, 0.1F, 0.2F, 0.0F, 0.0F, 0.0F);
        check(std::fabs(a.pitchRad() * kDeg) < 0.3F, "a long push: no nose-up is read (corrected)");
        check(std::fabs(a.dynamicG()[0] - (0.2F / kG)) < 0.003F, "a long push: the acceleration along is still there, 0.2 m/s2");
    }
    {
        sdv::vehicle::Attitude a;   // backward at -0.5 m/s turning left at 0.5 rad/s: the centripetal acceleration points to the right (negative y)
        drive(a, 10.0F, -0.5F, 0.0F, 0.5F, 0.0F, 0.0F);
        check(std::fabs(a.rollRad() * kDeg) < 0.2F, "backward in a corner: no lean is read");
        check(std::fabs(a.dynamicG()[1] + (0.25F / kG)) < 0.002F, "backward in a corner: 0.25 m/s2 to the right");
    }
    {
        sdv::vehicle::Attitude a;   // the same long corner and push, tilted: the tilt must still come out
        drive(a, 12.0F, 0.5F, 0.0F, 0.5F, 4.0F / kDeg, 2.0F / kDeg);
        check((std::fabs((a.rollRad() * kDeg) - 4.0F) < 0.3F) && (std::fabs((a.pitchRad() * kDeg) - 2.0F) < 0.3F), "a corner on a slope: roll 4 and pitch 2 degrees are still read");
    }
    std::printf(failures == 0 ? "all checks passed\n" : "%d checks FAILED\n", failures);
    return (failures == 0) ? 0 : 1;
}
