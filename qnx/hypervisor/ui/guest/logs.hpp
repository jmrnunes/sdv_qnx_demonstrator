/* The Logs application of the infotainment (C++17; development builds only): the safety path's record as the QNX host copies it (log_reader.hpp), newest at the
 * bottom, coloured by what a line is: a failure that a test injects in red, how the system reacts in yellow, its return to normal in green, a flaw (something it
 * should not have done) in white on a red bar, anything else in white. The test that is running is shown at the top. Dragging scrolls back; the view then stays
 * on the same lines while new ones arrive, and a button returns to the newest. Under the lines, dimmed: how many messages were lost one at a time outside tests,
 * which the host does not make lines of. Three buttons ask for the fault injection on the vehicle: a run of every test, a
 * stress run, and stop (tests/shm_log.h, `request`). A fourth switches the core's emergency braking off and on again, for recordings; it shows what was last
 * asked (on at the start), and the cluster shows "AEB OFF" while the core has it off. */
#ifndef SDV_GUEST_LOGS_HPP
#define SDV_GUEST_LOGS_HPP
#include <array>
#include <cstdint>

#include "../../tests/shm_log.h"
#include "application.hpp"
#include "layout.hpp"

namespace sdv::ui {

struct LogLine {
    std::uint32_t number{0U};   // 0: empty
    std::uint32_t level{SHM_LOG_PLAIN};
    std::uint32_t timeMs{0U};
    std::array<char, (SHM_LOG_WORDS * 4U) + 1U> text{};
};

/* What the screen holds of the record: line n (from 1) is in lines[(n - 1) % SHM_LOG_CAP]. */
struct LogBook {
    std::array<LogLine, SHM_LOG_CAP> lines{};
    std::uint32_t count{0U};      // the newest line
    std::uint32_t test{0U};       // the test that is running, 0 for none
    std::uint32_t singles{0U};    // messages lost one at a time outside tests, which have no lines
    std::uint32_t restarts{0U};   // goes up when the record starts anew
    bool heard{false};            // the host is writing
};

constexpr int kLogTop = 96;
constexpr int kLogRowHeight = 28;
constexpr int kLogRows = 20;
constexpr int kAskY = 20;         // the buttons that ask for the fault injection
constexpr int kAskH = 52;
constexpr int kAskW = 118;
constexpr int kRunX = 752;      // the buttons stand at the right, after the box with the running test
constexpr int kStressX = kRunX + kAskW + 10;
constexpr int kStopX = kStressX + kAskW + 10;
constexpr int kAebX = kStopX + kAskW + 10;   // emergency braking off and on
constexpr int kFootY = 682;       // the baseline of the count of single losses, under the lines
constexpr int kLiveX = 1040;      // the button back to the newest lines
constexpr int kLiveY = 636;
constexpr int kLiveW = 200;
constexpr int kLiveH = 52;

class LogsApp final : public Application {
public:
    LogBook& book() noexcept { return book_; }
    const LogBook& book() const noexcept { return book_; }
    /* How many of the newest lines are below the view: 0 follows the record. */
    int scrolledBack() const noexcept { return back_; }
    /* Emergency braking last asked off. */
    bool emergencyOff() const noexcept { return emergencyOff_; }

    /* The request made by the last press, if any, handed out once: its number grows with every press, SHM_LOG_ASK_... is in the lowest byte. */
    bool takeRequest(std::uint32_t& word) noexcept;

    bool touchDown(int x, int y) override;
    void touchMove(int x, int y) override;
    void touchUp() override;
    void close() override;
    void tick(double now, double dt) override;
    void draw(const Canvas& canvas, const Fonts& fonts, double time) const override;

private:
    int mostBack() const noexcept;
    void drawLine(const Canvas& canvas, const Fonts& fonts, const LogLine& line, int top) const;

    LogBook book_{};
    std::uint32_t asked_{0U};     // the number of requests made
    std::uint32_t request_{0U};   // the one not yet handed out, 0 for none
    bool emergencyOff_{false};
    int back_{0};
    int dragFromY_{0};
    int dragFromBack_{0};
    std::uint32_t seenCount_{0U};
    std::uint32_t seenRestarts_{0U};
};

}  // namespace sdv::ui
#endif
