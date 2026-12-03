/* The vehicle attitude application of the infotainment (README, later features; docs/architecture/infotainment_design.md and
 * docs/studies/S10; C++17, S12): the inclination (pitch and roll), the heading and the acceleration of the vehicle, in two modes
 * switched by a button:
 *   aircraft mode - an artificial horizon with a pitch ladder, a roll scale, a heading tape and a slip ball;
 *   raw mode      - four dials: compass heading, pitch, roll, and the acceleration seen from above.
 * Both warn before a limit is reached: yellow from kWarnDegrees, red from kRangeDegrees of pitch or roll (the scale ends there; beyond
 * it the display stays at its limit). In aircraft mode the colour of the ground changes. The data is the vehicle's, as the QNX host copies it to this guest
 * (vehicle_reader.hpp); without a host that gives it (the laptop's renders) it is simulated (tick), and the screen says which. The host gives no heading. */
#ifndef SDV_GUEST_ATTITUDE_HPP
#define SDV_GUEST_ATTITUDE_HPP
#include <cstdint>
#include <vector>

#include "application.hpp"

namespace sdv::ui {

enum class AttitudeMode : int { Aircraft = 0, Raw = 1 };

/* Where the values on the screen come from. */
enum class AttitudeSource : int { Simulated = 0, Vehicle = 1, NoData = 2 };

/* Degrees and g. */
struct AttitudeData {
    double pitch{0.0};
    double roll{0.0};
    double heading{0.0};        // only simulated: the vehicle's data holds none
    double lateral{0.0};        // sideways acceleration
    double longitudinal{0.0};   // forward acceleration
    AttitudeSource source{AttitudeSource::Simulated};
};

class AttitudeApp final : public Application {
public:
    static constexpr double kRangeDegrees = 45.0;   // the limit of the scale; red from here
    static constexpr double kWarnDegrees = 30.0;    // yellow from here

    /* Draws the static part of the four dials once (it needs the fonts). Call before the first draw. */
    void prepare(const Fonts& fonts);

    AttitudeMode mode() const noexcept { return mode_; }
    void setMode(AttitudeMode newMode) noexcept { mode_ = newMode; }
    const AttitudeData& data() const noexcept { return data_; }
    void setData(const AttitudeData& newData) noexcept { data_ = newData; }
    /* From now on the values come from outside, through setData(): nothing is simulated any more. */
    void useVehicle() noexcept
    {
        fed_ = true;
        data_ = AttitudeData{};
        data_.source = AttitudeSource::NoData;
    }

    /* The vehicle simulated: calm at first, then tilting further and further, then calm again (about 2 minutes), so every colour is seen. */
    static AttitudeData simulate(double t) noexcept;

    bool touchDown(int x, int y) override;
    void touchMove(int x, int y) override;
    void touchUp() override;
    void tick(double now, double dt) override;
    void draw(const Canvas& canvas, const Fonts& fonts, double time) const override;

private:
    void drawHorizon(const Canvas& canvas, const Fonts& fonts) const;
    void drawReadouts(const Canvas& canvas, const Fonts& fonts) const;
    void drawRaw(const Canvas& canvas, const Fonts& fonts) const;
    static void drawRawBackground(const Canvas& canvas, const Fonts& fonts);

    AttitudeMode mode_{AttitudeMode::Aircraft};
    AttitudeData data_{};
    bool fed_{false};
    std::vector<std::uint32_t> rawBackground_;   // the static part of the four dials, the size of the frame
};

}  // namespace sdv::ui
#endif
