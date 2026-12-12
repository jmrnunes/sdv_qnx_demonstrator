/* The instrument cluster scene (1024 x 600): a speed gauge on the left, a motor rpm gauge on the right, an information area and the gear
 * in the middle, a battery bar and a motor temperature bar, and a row of warning lights (C++17, docs/studies/S06, S08, S12). The layout
 * follows a reference picture the project author supplied (two round gauges, a centre column, a row of icons); every shape, icon and
 * colour here is drawn for this project, no artwork or brand mark is used.
 *
 * drawBackground() draws everything that does not change, once, into a background buffer (slow, smooth edges). draw() draws the parts
 * that change on top of a copy of that background, every frame (needles, numbers, bars, lights, message). No operating-system calls, so
 * the same code runs in the cluster app on the QNX host and in the self test on the laptop. */
#ifndef SDV_CLUSTER_SCENE_HPP
#define SDV_CLUSTER_SCENE_HPP
#include "../common/canvas.hpp"
#include "../common/font.hpp"

namespace sdv::cluster {

constexpr int kWidth = 1024;
constexpr int kHeight = 600;

/* A safety function on the telltales: quiet; acting now or about to (it blinks); or not able to act (steady, struck through). */
enum class Telltale : int { Quiet = 0, Acting = 1, Unavailable = 2 };

struct ClusterState {
    double speedKmh{0.0};         // 0 to 240
    double rpm{0.0};              // motor speed in revolutions per minute, 0 to 8000
    double batteryPct{0.0};       // 0 to 100
    double rangeKm{0.0};
    double socTempC{-1.0};        // temperature of the computer's processor chip in degrees C; negative = no reading
    char gear{'P'};               // 'P' 'R' 'N' 'D'
    bool absOn{false};
    bool obstacleOn{false};
    bool faultOn{false};
    bool brakeOn{false};
    bool batteryWarn{false};
    bool linkOk{false};
    bool lowBeamOn{false};        // the medium (dipped) beam, a green icon left of the gear selector
    bool highBeamOn{false};       // the high beam, a dark blue icon beside it
    bool turnLeft{false};         // already blinking: true = lit now
    bool turnRight{false};
    const char* message{""};      // up to about 14 characters, shown in the panel; a line break splits it into two lines
    Telltale emergencyBraking{Telltale::Quiet};
    Telltale stability{Telltale::Quiet};
    bool emergencyLit{true};      // while Acting: the blink's lit half
    bool stabilityLit{true};
    bool lampCheck{false};        // both safety telltales lit, as a check after the start
    bool liveData{false};         // read from the safety core; false: made up by the cluster itself, which the footer then says
    int cruiseKmh{0};             // the set speed while cruise control is on; 0: off
    const char* cruiseNote{""};   // beside it: what it is doing, or that it ended
    bool cruiseRefused{false};    // the newest of them was a request not granted
    unsigned cruiseEvents{0U};    // the core's count of ends and refusals, as last seen ...
    unsigned long long cruiseNoteUntilMs{0U};   // ... and until when the new one is told
    unsigned long frame{0U};
    double tripKm{0.0};
};

class ClusterScene {
public:
    /* Bakes the fonts. Call before drawBackground() and draw(); false if a font could not be baked. */
    bool init();

    void drawBackground(const sdv::ui::Canvas& canvas) const;
    void draw(const sdv::ui::Canvas& canvas, const ClusterState& state) const;

private:
    void drawGauge(const sdv::ui::Canvas& f, int cx, int cy, int vmax, int step, int redFrom, int labelDiv) const;
    void drawBarBackground(const sdv::ui::Canvas& f, int cx, int y, const char* left, const char* right) const;
    void drawIcons(const sdv::ui::Canvas& f, const ClusterState* state, bool litOnly) const;

    sdv::ui::Font tick_, big_, unit_, unit2_, end_, cap_, info_, sub_, msg_, gear_, icon_, foot_;
};

}  // namespace sdv::cluster
#endif
