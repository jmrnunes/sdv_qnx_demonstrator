/* See music.hpp. */
#include "music.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

#include "layout.hpp"
#include "../common/text.hpp"

namespace sdv::ui {

namespace {

/* The list is longer than the area it is shown in (that is why it scrolls); the scroll offset goes from 0 to this. */
constexpr double kMaxScroll = static_cast<double>((kTracks * kItemH) - kListH);
static_assert(kMaxScroll > 0.0, "the track list must be longer than its area");

}  // namespace

bool MusicApp::touchDown(int x, int y)
{
    bool takesDrag = false;
    if (std::hypot(static_cast<double>(x - kPlayCx), static_cast<double>(y - kPlayCy)) < 48.0) {
        playing_ = !playing_;
    } else if (inside(x, y, kListX, kListY, kListW, kListH)) {
        takesDrag = true;
        dragStartY_ = y;
        dragStartScroll_ = scroll_;
        dragMoved_ = false;
    } else {
        // elsewhere: nothing
    }
    return takesDrag;
}

void MusicApp::touchMove(int /*x*/, int y)
{
    if (std::abs(y - dragStartY_) > 14) {
        dragMoved_ = true;
    }
    if (dragMoved_) {
        scroll_ = clampValue(dragStartScroll_ - static_cast<double>(y - dragStartY_), 0.0, kMaxScroll);
    }
}

void MusicApp::touchUp()
{
    if (!dragMoved_) {   // a touch that did not move selects the track under it
        const int i = static_cast<int>((static_cast<double>(dragStartY_ - kListY) + scroll_) / static_cast<double>(kItemH));
        if ((i >= 0) && (i < kTracks)) {
            track_ = i;
            playing_ = true;
        }
    }
}

void MusicApp::tick(double /*now*/, double dt)
{
    const float fall = static_cast<float>(dt * 2.0);   // a bar falls from the top to the bottom in half a second
    for (std::size_t i = 0U; i < bars_.size(); ++i) {
        bars_[i] = (target_[i] >= bars_[i]) ? target_[i] : std::max(target_[i], bars_[i] - fall);
    }
}

void MusicApp::draw(const Canvas& f, const Fonts& fonts, double /*time*/) const
{
    f.rect(kListX, kListY, kListW, kListH, kPanelDark);
    for (int i = 0; i < kTracks; ++i) {
        const int y = kListY + static_cast<int>((static_cast<double>(i * kItemH)) - scroll_);
        if (((y + kItemH) < kListY) || (y > (kListY + kListH))) {
            continue;
        }
        const bool sel = (i == track_);
        f.rect(kListX, y, kListW, kItemH - 2, sel ? kPanel : kPanelDark);
        if (sel) {
            f.rect(kListX, y, 6, kItemH - 2, kAccent);
        }
        if (sel && playing_) {
            f.triangle(static_cast<float>(kListX + 26), static_cast<float>((y + (kItemH / 2)) - 12), static_cast<float>(kListX + 26), static_cast<float>(y + (kItemH / 2) + 10),
                       static_cast<float>(kListX + 44), static_cast<float>((y + (kItemH / 2)) - 1), kAccent);
        }
        const bool real = hasTrack_ && (i == 0);
        TextBuffer<64> name;
        if (real) {
            name.append(title_.c_str());
        } else {
            name.append("Track ").appendInt(i + 1, 2);
        }
        static_cast<void>(fonts.item.draw(f, static_cast<float>(kListX + 64), static_cast<float>(y + 42), sel ? kText : rgb(200U, 208U, 225U), name.c_str()));
        static_cast<void>(fonts.sub.draw(f, static_cast<float>(kListX + 64), static_cast<float>(y + 72), kDim, real ? format_.c_str() : "placeholder"));
        TextBuffer<48> length;
        if (real) {
            length.appendInt(seconds_ / 60).append(":").appendInt(seconds_ % 60, 2);
        } else {
            length.appendInt(2 + ((i * 7) % 3)).append(":").appendInt((i * 17) % 60, 2);
        }
        static_cast<void>(fonts.sub.draw(f, static_cast<float>(kListX + kListW - 24) - fonts.sub.width(length.c_str()), static_cast<float>(y + 42), kDim, length.c_str()));
    }
    f.rect(kListX, 0, kListW, kListY, kBackground);                                     // hides what the scroll pushed outside the list
    f.rect(kListX, kListY + kListH, kListW, kBarY - kListY - kListH, kBackground);
    // the scroll bar
    const int th = static_cast<int>(static_cast<double>(kListH * kListH) / static_cast<double>(kTracks * kItemH));
    const int ty = kListY + static_cast<int>(static_cast<double>(kListH - th) * scroll_ / kMaxScroll);
    f.rect((kListX + kListW) - 6, ty, 4, th, kDim);
    static_cast<void>(fonts.title.draw(f, static_cast<float>(kAreaX + 30), 56.0F, kText, "Music"));

    f.rect(kVisX, kVisY, kVisW, kVisH, kPanelDark);                                     // the animation: bars that follow the sound
    constexpr int barWidth = (kVisW - 40) / kSpectrumBands;
    for (int i = 0; i < kSpectrumBands; ++i) {
        const double k = static_cast<double>(i) / static_cast<double>(kSpectrumBands - 1);
        const double h = 6.0 + (static_cast<double>(kVisH - 60) * clampValue(static_cast<double>(bars_[static_cast<std::size_t>(i)]), 0.0, 1.0));
        const Colour c = rgb(static_cast<std::uint32_t>(40.0 + (215.0 * k)), static_cast<std::uint32_t>(120.0 + (70.0 * (1.0 - std::fabs((2.0 * k) - 1.0)))), static_cast<std::uint32_t>(220.0 - (160.0 * k)));
        f.rect(kVisX + 20 + (i * barWidth) + 2, kVisY + kVisH - 20 - static_cast<int>(h), barWidth - 4, static_cast<int>(h), c);
    }
    TextBuffer<64> name;
    if (hasTrack_ && (track_ == 0)) {
        name.append(title_.c_str());
    } else {
        name.append("Track ").appendInt(track_ + 1, 2);
    }
    static_cast<void>(fonts.item.draw(f, static_cast<float>(kVisX), 548.0F, kText, name.c_str()));
    static_cast<void>(fonts.sub.draw(f, static_cast<float>(kVisX), 578.0F, kDim, playing_ ? "playing" : "paused"));
    f.disc(static_cast<float>(kPlayCx), static_cast<float>(kPlayCy), 44.0F, kSelected);
    if (playing_) {
        f.rect(kPlayCx - 14, kPlayCy - 16, 8, 32, kText);
        f.rect(kPlayCx + 6, kPlayCy - 16, 8, 32, kText);
    } else {
        f.triangle(static_cast<float>(kPlayCx - 12), static_cast<float>(kPlayCy - 18), static_cast<float>(kPlayCx - 12), static_cast<float>(kPlayCy + 18), static_cast<float>(kPlayCx + 18), static_cast<float>(kPlayCy), kText);
    }
}

}  // namespace sdv::ui
