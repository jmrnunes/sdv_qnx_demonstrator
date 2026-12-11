/* The infotainment's rear-steering mode (docs/architecture/rear_steering.md; C++17, no operating system calls, so the laptop tests use it). In the bar of
 * applications. While it is switched on, it answers every new motion sample of the vehicle with a rear angle computed by the law below; the safety core
 * applies it as asked, and its stability control overrides it while it corrects (qnx/safety_core/rear_steer.hpp). It also answers every change of the front
 * angle at once, so that the rear follows the steering without waiting for the next sample. Switched off, it sends nothing and the core
 * brings the rear back to the centre. The switch and the slider can be changed only in P.
 *
 * The law (decided by the author, 2026-12-11), speeds full-size as the core gives them:
 *   rear = -share * fade(speed) * front
 *   fade = 1 up to 25 km/h, falling in a straight line to 0 at 40 km/h, 0 above
 *   share: the slider, from a third of the front angle to all of it
 * The speed is damped by a first-order low pass, so that a jump in the speed reading does not jerk the rear wheels. */
#ifndef SDV_GUEST_REAR_APP_HPP
#define SDV_GUEST_REAR_APP_HPP
#include <cstdint>

#include "application.hpp"
#include "layout.hpp"

namespace sdv::ui {

/* What the host gives for the rear steering (tests/shm_vehicle.h). */
struct RearData {
    bool current{false};             // the front angle and its sample's counter are current
    unsigned gear{0U};               // 'P' 'R' 'N' 'D'; 0: not known
    int frontDeciDeg{0};             // the front angle the core commands for the driver's steering, 0.1 degree, positive left
    std::uint32_t motionCounter{0U}; // the vehicle's newest motion sample, which the core pairs the answer with
    bool speedCurrent{false};        // the speed is current
    unsigned speedKmh{0U};           // its size, full-size km/h (also in reverse)
    bool applying{false};            // the safety core's report
    int appliedDeciDeg{0};
    unsigned ageMs{0U};              // the round trip the core measured last
};

constexpr double kRearFullUpToKmh = 25.0;
constexpr double kRearNoneFromKmh = 40.0;
constexpr int kRearShareMinPct = 33;    // a third of the front angle
constexpr int kRearShareMaxPct = 100;   // the front angle itself
constexpr double kRearSpeedFilterS = 0.5;   // the damper's time constant; a guess

/* How much of the opposite steering is left at `speedKmh`: 1 up to 25 km/h, 0 from 40 km/h, a straight line between. */
double rearFade(double speedKmh) noexcept;
/* The rear angle the law gives, in 0.1 degree, positive left. */
std::int16_t rearAngleDeciDeg(int frontDeciDeg, double speedKmh, int sharePct) noexcept;

class RearApp final : public Application {
public:
    static constexpr int kSwitchX = 760;    // the controls' places (the self test presses them)
    static constexpr int kSwitchY = 150;
    static constexpr int kSwitchW = 300;
    static constexpr int kSwitchH = 100;
    static constexpr int kSliderX = 760;
    static constexpr int kSliderY = 330;
    static constexpr int kSliderW = 440;
    static constexpr int kSliderH = 80;     // the band that takes a touch; the track is drawn in its middle

    void setData(const RearData& data) noexcept;
    const RearData& data() const noexcept { return data_; }
    /* The next angle to hand to the host and the motion sample it goes with, if there is one: while on, for every new sample and every change of the front angle. */
    bool takeRequest(std::int16_t& angleDeciDeg, std::uint32_t& motionCounter) noexcept;

    bool on() const noexcept { return on_; }
    int sharePct() const noexcept { return sharePct_; }
    double dampedKmh() const noexcept { return dampedKmh_; }
    /* The settings can be changed: the vehicle reports P. */
    bool settable() const noexcept { return data_.current && (data_.gear == static_cast<unsigned>('P')); }

    bool touchDown(int x, int y) override;
    void touchMove(int x, int y) override;
    void touchUp() override;
    void tick(double now, double dt) override;
    void draw(const Canvas& canvas, const Fonts& fonts, double time) const override;

private:
    void slide(int x) noexcept;
    void drawWheels(const Canvas& canvas, const Fonts& fonts) const;
    void drawControls(const Canvas& canvas, const Fonts& fonts) const;

    RearData data_{};
    bool on_{false};
    int sharePct_{kRearShareMaxPct};
    bool damped_{false};             // the damper holds a speed (it starts from the first one heard, not from 0)
    double dampedKmh_{0.0};
    std::uint32_t answered_{0U};     // the motion sample last answered
    int answeredFront_{0};           // and the front angle
    bool sliding_{false};
};

}  // namespace sdv::ui
#endif
