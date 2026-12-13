/* See logs.hpp. */
#include "logs.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "../common/text.hpp"

namespace sdv::ui {

namespace {

constexpr int kTimeX = kAreaX + 24;
constexpr int kTextX = kAreaX + 140;
constexpr int kTestX = 330;   // the box with the running test
constexpr int kTestY = 20;
constexpr int kTestW = 402;
constexpr int kTestH = 52;

constexpr Colour kGreen = rgb(80U, 220U, 120U);
constexpr Colour kFlawBar = rgb(190U, 24U, 24U);
constexpr Colour kWhite = rgb(255U, 255U, 255U);

Colour lineColour(std::uint32_t level) noexcept
{
    switch (level) {
        case SHM_LOG_INJECTED: return kWarningRed;
        case SHM_LOG_REACTION: return kYellow;
        case SHM_LOG_RECOVERY: return kGreen;
        case SHM_LOG_FLAW: return kWhite;
        default: return kText;
    }
}

/* Minutes, seconds and thousandths since the host started. */
TextBuffer<16> timeText(std::uint32_t ms)
{
    TextBuffer<16> t;
    t.appendInt(static_cast<int>(ms / 60000U)).append(":").appendInt(static_cast<int>((ms / 1000U) % 60U), 2).append(".").appendInt(static_cast<int>(ms % 1000U), 3);
    return t;
}

}  // namespace

int LogsApp::mostBack() const noexcept
{
    const std::uint32_t kept = std::min<std::uint32_t>(book_.count, SHM_LOG_CAP);
    return std::max(0, static_cast<int>(kept) - kLogRows);
}

bool LogsApp::takeRequest(std::uint32_t& word) noexcept
{
    word = request_;
    request_ = 0U;
    return word != 0U;
}

bool LogsApp::touchDown(int x, int y)
{
    static constexpr std::array<std::pair<int, std::uint32_t>, 3U> kButtons{{{kRunX, SHM_LOG_ASK_RUN}, {kStressX, SHM_LOG_ASK_STRESS}, {kStopX, SHM_LOG_ASK_STOP}}};
    for (const auto& button : kButtons) {
        if (inside(x, y, button.first, kAskY, kAskW, kAskH)) {
            ++asked_;
            request_ = (asked_ << 8U) | button.second;
            return false;
        }
    }
    if (inside(x, y, kAebX, kAskY, kAskW, kAskH)) {
        emergencyOff_ = !emergencyOff_;
        ++asked_;
        request_ = (asked_ << 8U) | (emergencyOff_ ? SHM_LOG_ASK_AEB_OFF : SHM_LOG_ASK_AEB_ON);
        return false;
    }
    if ((back_ > 0) && inside(x, y, kLiveX, kLiveY, kLiveW, kLiveH)) {
        back_ = 0;
        return false;
    }
    dragFromY_ = y;
    dragFromBack_ = back_;
    return true;
}

void LogsApp::touchMove(int /*x*/, int y)
{
    back_ = std::clamp(dragFromBack_ + ((y - dragFromY_) / kLogRowHeight), 0, mostBack());   // pulling down brings older lines into view
}

void LogsApp::touchUp() {}

void LogsApp::close() { back_ = 0; }

void LogsApp::tick(double /*now*/, double /*dt*/)
{
    if (book_.restarts != seenRestarts_) {
        seenRestarts_ = book_.restarts;
        back_ = 0;
        dragFromBack_ = 0;
    } else if ((back_ > 0) && (book_.count > seenCount_)) {   // scrolled back: the view stays on its lines while new ones arrive
        const int fresh = static_cast<int>(book_.count - seenCount_);
        back_ += fresh;
        dragFromBack_ += fresh;
    } else {
        // following the record
    }
    seenCount_ = book_.count;
    back_ = std::min(back_, mostBack());
}

void LogsApp::drawLine(const Canvas& canvas, const Fonts& fonts, const LogLine& line, int top) const
{
    const float baseline = static_cast<float>(top + 20);
    if (line.level == SHM_LOG_FLAW) {
        canvas.rect(kAreaX + 12, top + 1, kAreaWidth - 24, kLogRowHeight - 2, kFlawBar);
    }
    static_cast<void>(fonts.sub.draw(canvas, static_cast<float>(kTimeX), baseline, (line.level == SHM_LOG_FLAW) ? kWhite : kDim, timeText(line.timeMs).c_str()));
    const Canvas room = canvas.window(0, top, (kAreaX + kAreaWidth) - 16, kLogRowHeight);   // a long line is cut off at the edge
    static_cast<void>(fonts.sub.draw(room, static_cast<float>(kTextX), 20.0F, lineColour(line.level), line.text.data()));
}

void LogsApp::draw(const Canvas& canvas, const Fonts& fonts, double /*time*/) const
{
    static_cast<void>(fonts.title.draw(canvas, static_cast<float>(kAreaX + 30), 56.0F, kText, "Logs"));
    struct Button {
        int x;
        const char* name;
        Colour colour;
    };
    const std::array<Button, 4U> buttons{{{kRunX, "Run", kPanel},
                                           {kStressX, "Stress", kPanel},
                                           {kStopX, "Stop", kFlawBar},
                                           {kAebX, emergencyOff_ ? "AEB OFF" : "AEB ON", emergencyOff_ ? kFlawBar : kPanel}}};
    for (const Button& button : buttons) {
        canvas.rect(button.x, kAskY, kAskW, kAskH, book_.heard ? button.colour : kPanelDark);
        canvas.frame(button.x, kAskY, kAskW, kAskH, 2, kPanel);
        fonts.label.drawCentered(canvas, static_cast<float>(button.x + (kAskW / 2)), static_cast<float>(kAskY + (kAskH / 2)), book_.heard ? kWhite : kDim, button.name);
    }
    TextBuffer<48> running;
    if (!book_.heard) {
        running.append("no record from the QNX host");
    } else if (book_.test != 0U) {
        running.append("TEST ").appendUnsigned(book_.test).append(" running");
    } else {
        running.append("no test running");
    }
    const bool testing = book_.heard && (book_.test != 0U);
    canvas.rect(kTestX, kTestY, kTestW, kTestH, testing ? kFlawBar : kPanelDark);
    canvas.frame(kTestX, kTestY, kTestW, kTestH, 2, testing ? kWarningRed : kPanel);
    fonts.label.drawCentered(canvas, static_cast<float>(kTestX + (kTestW / 2)), static_cast<float>(kTestY + (kTestH / 2)), testing ? kWhite : (book_.heard ? kDim : kYellow),
                             running.c_str());
    const std::uint32_t newest = (book_.count > static_cast<std::uint32_t>(back_)) ? (book_.count - static_cast<std::uint32_t>(back_)) : 0U;
    for (int row = 0; row < kLogRows; ++row) {   // from the bottom up
        const std::uint32_t above = static_cast<std::uint32_t>(row);
        if (newest <= above) {
            break;
        }
        const std::uint32_t number = newest - above;
        const LogLine& line = book_.lines[(number - 1U) % SHM_LOG_CAP];
        if (line.number == number) {
            drawLine(canvas, fonts, line, kLogTop + ((kLogRows - 1 - row) * kLogRowHeight));
        }
    }
    if (book_.singles > 0U) {
        TextBuffer<64> singles;
        singles.append("single messages lost outside tests: ").appendUnsigned(book_.singles);
        static_cast<void>(fonts.sub.draw(canvas, static_cast<float>(kTextX), static_cast<float>(kFootY), kDim, singles.c_str()));
    }
    if (back_ > 0) {
        canvas.rect(kLiveX, kLiveY, kLiveW, kLiveH, kSelected);
        TextBuffer<32> live;
        live.append("Live  (").appendInt(back_).append(" newer)");
        fonts.label.drawCentered(canvas, static_cast<float>(kLiveX + (kLiveW / 2)), static_cast<float>(kLiveY + (kLiveH / 2)), kWhite, live.c_str());
    }
}

}  // namespace sdv::ui
