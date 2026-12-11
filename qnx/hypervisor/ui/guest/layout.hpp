/* Geometry, colours and the list of applications of the infotainment scene (1280 x 800), as in docs/architecture/infotainment_design.md
 * (C++17, docs/studies/S12). The numbers are those of the first version (S09, S10). */
#ifndef SDV_GUEST_LAYOUT_HPP
#define SDV_GUEST_LAYOUT_HPP
#include <array>

#include "../common/canvas.hpp"

namespace sdv::ui {

constexpr int kWidth = 1280;
constexpr int kHeight = 800;
constexpr int kColumnWidth = 120;                 // the constant column: x 0 to 119
constexpr int kBarY = 700;                        // the application bar: y 700 to 799, x 120 to 1279
constexpr int kAreaX = kColumnWidth;
constexpr int kAreaWidth = kWidth - kColumnWidth;

constexpr int kKnobCx = 60;
constexpr int kKnobCy = 78;
constexpr double kKnobSweepStart = 135.0;         // the scale starts at the bottom left and sweeps 270 degrees clockwise
constexpr double kKnobSweep = 270.0;
/* Home, back, open applications: centres of the three buttons, spaced evenly with the knob (y 78) and the hazard button (y 700): 155.5 px apart. */
constexpr std::array<int, 3> kColumnIconY{{234, 389, 545}};
constexpr int kHazardCy = 700;

constexpr int kTracks = 12;
constexpr int kListX = 150;
constexpr int kListY = 90;
constexpr int kListW = 490;
constexpr int kListH = 550;
constexpr int kItemH = 92;
constexpr int kVisX = 680;
constexpr int kVisY = 90;
constexpr int kVisW = 570;
constexpr int kVisH = 400;
constexpr int kPlayCx = 1190;
constexpr int kPlayCy = 580;

constexpr int kCardW = 260;                       // the cards of the open-applications list
constexpr int kCardH = 170;
constexpr int kCardY = 230;

constexpr Colour kBackground = rgb(18U, 22U, 34U);
constexpr Colour kColumnColour = rgb(12U, 15U, 24U);
constexpr Colour kPanel = rgb(34U, 42U, 62U);
constexpr Colour kPanelDark = rgb(26U, 32U, 48U);
constexpr Colour kSelected = rgb(40U, 120U, 220U);
constexpr Colour kText = rgb(235U, 240U, 250U);
constexpr Colour kDim = rgb(120U, 130U, 155U);
constexpr Colour kAccent = rgb(255U, 190U, 60U);
constexpr Colour kRed = rgb(214U, 36U, 36U);
constexpr Colour kYellow = rgb(255U, 196U, 0U);
constexpr Colour kWarningRed = rgb(255U, 70U, 60U);

/* A development build (SDV_BUILD=development, build_guest.sh) has one application more, Logs, at the end of the bar; a production build has neither it nor its code. */
#ifdef SDV_LOG_APP
enum class AppId : int { Music = 0, Attitude, Navigation, Climate, Phone, Settings, RearSteering, Logs };
constexpr int kAppCount = 8;

constexpr std::array<const char*, kAppCount> kAppNames{{"Music", "Attitude", "Navigation", "Climate", "Phone", "Settings", "Rear steering", "Logs"}};
#else
enum class AppId : int { Music = 0, Attitude, Navigation, Climate, Phone, Settings, RearSteering };
constexpr int kAppCount = 7;

constexpr std::array<const char*, kAppCount> kAppNames{{"Music", "Attitude", "Navigation", "Climate", "Phone", "Settings", "Rear steering"}};
#endif

constexpr const char* appName(int index) noexcept { return kAppNames[static_cast<std::size_t>(index)]; }

/* The touch phases, with the values of the touch ring's events (tests/shm_touch.h). */
enum class TouchPhase : unsigned { Down = 1U, Move = 2U, Up = 3U };

constexpr bool inside(int x, int y, int rx, int ry, int rw, int rh) noexcept
{
    return (x >= rx) && (x < (rx + rw)) && (y >= ry) && (y < (ry + rh));
}

}  // namespace sdv::ui
#endif
