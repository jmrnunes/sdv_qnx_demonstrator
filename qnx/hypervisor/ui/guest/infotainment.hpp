/* The infotainment scene (1280 x 800), first version of the design in docs/architecture/infotainment_design.md (C++17,
 * docs/studies/S12):
 *   - a column on the left, the full height of the screen, that never changes place or look: volume knob, home, back,
 *     open applications and the hazard button at the bottom;
 *   - a bar of application icons along the bottom, to the right of the column;
 *   - the main area with the open application (music, attitude, rear steering, or a placeholder), the list of open applications, or the home screen, which has a button
 *     for cruise control: it proposes to switch it on and opens its view (cruise_app.hpp).
 * The class owns the applications and the state of the shell, handles the touch events and draws. No operating-system calls, so the
 * same code runs in the Linux guest and in the self test on the laptop. drawBackground() draws what never changes (once, slow, smooth
 * edges); draw() draws the rest on a copy of it every frame. The pictograms are drawn for this project (placeholders until chosen
 * icons are supplied). The hazard button asks the safety core for the hazard lights (since 2026-12-11; S09 had it only show its state): a press asks for the
 * opposite of what is shown, and what is shown is what the core commands (the remote's switch and the safe state included) while that is current, the button's
 * own state otherwise. */
#ifndef SDV_GUEST_INFOTAINMENT_HPP
#define SDV_GUEST_INFOTAINMENT_HPP
#include <array>
#include <cstdint>

#include "application.hpp"
#include "attitude.hpp"
#include "cruise_app.hpp"
#include "fonts.hpp"
#include "layout.hpp"
#ifdef SDV_LOG_APP
#include "logs.hpp"
#endif
#include "music.hpp"
#include "rear_app.hpp"

namespace sdv::ui {

/* The applications that are only placeholders: they open, say so, and do nothing. */
class PlaceholderApp final : public Application {
public:
    explicit PlaceholderApp(int app) noexcept : app_(app) {}

    bool touchDown(int x, int y) override;
    void touchMove(int x, int y) override;
    void touchUp() override;
    void tick(double now, double dt) override;
    void draw(const Canvas& canvas, const Fonts& fonts, double time) const override;

private:
    int app_;
};

class Infotainment {
public:
    Infotainment() noexcept;

    /* Bakes the fonts and draws what is made once. Call before drawBackground() and draw(); false if a font could not be baked. */
    bool init();

    void drawBackground(const Canvas& canvas) const;
    void draw(const Canvas& canvas) const;

    /* One touch event at x, y in frame pixels. Buttons act when the finger goes down, like a press. */
    void touch(int x, int y, TouchPhase phase);
    /* Advance the animations: `now` seconds since the program started, `dt` seconds since the last call. */
    void tick(double now, double dt);

    /* What the sound path and the program's log read. */
    double volume() const noexcept { return volume_; }
    bool playing() const noexcept { return music_.playing(); }
    int track() const noexcept { return music_.track(); }

    /* Set-up for the program start and for the self test. */
    void setVolume(double newVolume) noexcept { volume_ = newVolume; }
    void setHazard(bool on) noexcept { hazardOn_ = on; }
    /* The lights the core commands, from the host (`current` false: not known, the button shows its own state). */
    void setHazardLit(bool current, bool lit) noexcept
    {
        hazardKnown_ = current;
        hazardLit_ = lit;
    }
    /* A request of the button to hand to the host (tests/shm_vehicle.h, `hazard_request`): true once per press. */
    bool takeHazardRequest(std::uint32_t& word) noexcept;
    void setTime(double seconds) noexcept { time_ = seconds; }
    void show(int app) noexcept { current_ = app; }              // -1 = the home screen
    void setOpen(int app, bool isOpened) noexcept { open_[static_cast<std::size_t>(app)] = isOpened; }
    void setSwitcher(bool on) noexcept { switcher_ = on; }
    int current() const noexcept { return current_; }
    bool switcherShown() const noexcept { return switcher_; }
    bool hazardOn() const noexcept { return hazardKnown_ ? hazardLit_ : hazardOn_; }   // as shown
    bool isOpen(int app) const noexcept { return open_[static_cast<std::size_t>(app)]; }
    MusicApp& music() noexcept { return music_; }
    AttitudeApp& attitude() noexcept { return attitude_; }
    CruiseApp& cruise() noexcept { return cruise_; }
    RearApp& rear() noexcept { return rear_; }
    bool cruiseShown() const noexcept { return cruiseShown_; }
#ifdef SDV_LOG_APP
    LogsApp& logs() noexcept { return logs_; }
#endif

    /* Where the buttons of the bar are (the self test presses them). */
    static int slotX(int i) noexcept { return kAreaX + ((kAreaWidth * i) / kAppCount); }
    static int slotWidth() noexcept { return kAreaWidth / kAppCount; }
    static constexpr int kCruiseIconX = 1170;            // the home screen's button for cruise control
    static constexpr int kCruiseIconY = 590;
    static constexpr int kCruiseIconR = 62;

private:
    enum class Drag { None, Knob, App };

    void open(int app) noexcept;
    void drawColumn(const Canvas& canvas) const;
    void drawBar(const Canvas& canvas) const;
    void drawHome(const Canvas& canvas) const;
    void drawCruiseButton(const Canvas& canvas) const;
    void drawSwitcher(const Canvas& canvas) const;
    static int cardX(int k) noexcept { return kAreaX + 60 + (k * 290); }   // k-th card of the open-applications list
    static double knobValue(int x, int y) noexcept;

    Fonts fonts_;
    MusicApp music_;
    AttitudeApp attitude_;
    PlaceholderApp navigation_;
    PlaceholderApp climate_;
    PlaceholderApp phone_;
    PlaceholderApp settings_;
    RearApp rear_;
    CruiseApp cruise_;                      // not in the bar: opened from the home screen
    bool cruiseShown_{false};
#ifdef SDV_LOG_APP
    LogsApp logs_;
#endif
    std::array<Application*, kAppCount> apps_;

    double time_{0.0};                      // seconds since the program started: drives the animations
    int touchX_{0};                         // the last touch, drawn as a small ring while the finger is down
    int touchY_{0};
    bool touchDown_{false};
    int current_{-1};                       // the application shown, -1 = the home screen
    std::array<bool, kAppCount> open_{};    // running (listed under "open applications")
    bool switcher_{false};                  // the list of open applications is shown
    double volume_{0.5};                    // 0..1, the knob
    bool hazardOn_{false};                  // what the button last asked for
    bool hazardKnown_{false};               // the core's commanded lights are current
    bool hazardLit_{false};                 // and they include the hazard lights
    std::uint32_t hazardNumber_{0U};        // of the button's requests, 1 and up
    std::uint32_t hazardWord_{0U};
    bool hazardWaiting_{false};
    Drag drag_{Drag::None};
};

}  // namespace sdv::ui
#endif
