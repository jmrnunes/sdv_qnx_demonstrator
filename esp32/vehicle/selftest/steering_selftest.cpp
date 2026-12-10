/* The measured steering curve (config/vehicle_calibration.json) as the vehicle reads it: forwards for the angle it reports, backwards for the angle the rear is told. */
#include "sim_signals.hpp"

#include <cmath>
#include <cstdio>

namespace {

constexpr float kDegPerRadian = 57.29578F;

int failures = 0;

void check(bool good, const char* what)
{
    std::printf("%s  %s\n", good ? "PASS" : "FAIL", what);
    failures += good ? 0 : 1;
}

bool near(float value, float expected, float margin)
{
    return std::fabs(value - expected) <= margin;
}

}  // namespace

int main()
{
    using sdv::sim::frontRadians;
    using sdv::sim::steeringShare;

    check(near(frontRadians(-37) * kDegPerRadian, 8.3F, 0.2F) && near(frontRadians(-77) * kDegPerRadian, 15.2F, 0.2F) && near(frontRadians(-96) * kDegPerRadian, 20.3F, 0.2F),
          "the table passes through the three measured points");
    check(near(frontRadians(0), 0.0F, 0.0001F) && near(steeringShare(0.0F), 0.0F, 0.0001F), "straight ahead is the middle");
    bool back = true;
    for (int pct = -100; pct <= 100; ++pct) {
        back = back && near(steeringShare(frontRadians(static_cast<int8_t>(pct)) * kDegPerRadian), -static_cast<float>(pct) / 100.0F, 0.002F);
    }
    check(back, "read backwards it gives the position again, left positive, over the whole travel");
    check(near(steeringShare(15.0F), 0.757F, 0.01F) && near(steeringShare(-15.0F), -0.757F, 0.01F), "15 degrees asked is about three quarters of the travel, either side");
    check(near(steeringShare(40.0F), 1.0F, 0.0001F) && near(steeringShare(-40.0F), -1.0F, 0.0001F), "an angle beyond the ends stays at the end of the travel");

    std::printf("%s\n", (failures == 0) ? "all checks passed" : "CHECKS FAILED");
    return (failures == 0) ? 0 : 1;
}
