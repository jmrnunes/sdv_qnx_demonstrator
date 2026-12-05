/* The infotainment's cruise control view (docs/architecture/cruise_control.md; C++17, no operating system calls, so the self test uses it). Opened from the
 * home screen. It shows what the safety core reports and makes proposals: switch on at the present speed, switch off, another set speed. The arrows count a new
 * speed up or down; it blinks, and a moment after the last press it is proposed. Nothing here decides anything: the core does (qnx/safety_core/cruise.hpp). */
#ifndef SDV_GUEST_CRUISE_APP_HPP
#define SDV_GUEST_CRUISE_APP_HPP
#include <cstdint>

#include "application.hpp"
#include "layout.hpp"

namespace sdv::ui {

/* What the host gives of the vehicle's speed and cruise control (tests/shm_vehicle.h). */
struct CruiseData {
    bool current{false};
    unsigned speedKmh{0U};
    bool active{false};
    unsigned setKmh{0U};
    unsigned targetKmh{0U};
    unsigned flags{0U};     // CruiseReport's bits
    unsigned why{0U};       // CruiseEnd
    unsigned events{0U};
};

class CruiseApp final : public Application {
public:
    static constexpr int kStepKmh = 5;
    static constexpr double kProposeAfterS = 2.0;   // after the last press of an arrow
    static constexpr double kNoteS = 4.0;           // why it ended or was refused is shown this long

    static constexpr int kArrowX = 1010;            // the arrows' and the button's places (the self test presses them)
    static constexpr int kArrowW = 160;
    static constexpr int kUpY = 150;
    static constexpr int kDownY = 360;
    static constexpr int kArrowH = 140;
    static constexpr int kButtonX = 420;
    static constexpr int kButtonY = 560;
    static constexpr int kButtonW = 280;
    static constexpr int kButtonH = 100;

    /* Proposes to hold the present speed, if cruise control is off. */
    void activate() noexcept;
    void setData(const CruiseData& data) noexcept;
    const CruiseData& data() const noexcept { return data_; }
    /* The next proposal to hand to the host, if there is one (the word of tests/shm_vehicle.h). */
    bool takeProposal(std::uint32_t& word) noexcept;
    /* The speed counted with the arrows and not yet taken over; 0: none. */
    int pendingKmh() const noexcept { return pendingKmh_; }

    bool touchDown(int x, int y) override;
    void touchMove(int x, int y) override;
    void touchUp() override;
    void tick(double now, double dt) override;
    void draw(const Canvas& canvas, const Fonts& fonts, double time) const override;

private:
    void propose(unsigned what, unsigned kmh) noexcept;
    void count(int step) noexcept;

    CruiseData data_{};
    double now_{0.0};
    int pendingKmh_{0};
    double changedAt_{0.0};
    bool sent_{false};
    double sentAt_{0.0};
    bool noted_{false};
    bool notedWasOn_{false};
    double notedAt_{0.0};
    std::uint32_t number_{0U};
    std::uint32_t word_{0U};
    bool waiting_{false};
};

}  // namespace sdv::ui
#endif
