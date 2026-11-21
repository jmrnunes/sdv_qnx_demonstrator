/* The music application: a list of tracks that scrolls with a drag, a play button and an animation in the style of the visualisers of
 * older media players (docs/architecture/infotainment_design.md; C++17, docs/studies/S12). The tracks are placeholders; whether it plays
 * and which one is read by the program that sends the sound to the host (S11). The animation runs on made-up data. */
#ifndef SDV_GUEST_MUSIC_HPP
#define SDV_GUEST_MUSIC_HPP
#include <string>
#include <utility>

#include "application.hpp"
#include "spectrum.hpp"

namespace sdv::ui {

class MusicApp final : public Application {
public:
    bool playing() const noexcept { return playing_; }
    int track() const noexcept { return track_; }

    /* Set-up for the program start and for the self test. */
    void setPlaying(bool isPlaying) noexcept { playing_ = isPlaying; }
    void setTrack(int newTrack) noexcept { track_ = newTrack; }
    /* The real track, shown as the first entry of the list: its title, its length in seconds and a line about its format. */
    void setTrackInfo(std::string title, double seconds, std::string format)
    {
        title_ = std::move(title);
        seconds_ = static_cast<int>(seconds + 0.5);
        format_ = std::move(format);
        hasTrack_ = true;
    }
    /* The levels (0..1) the bars move to; the bars rise at once and fall back over about half a second. */
    void setSpectrum(const Spectrum& levels) noexcept { target_ = levels; }
    void setScroll(double newScroll) noexcept { scroll_ = newScroll; }
    double scroll() const noexcept { return scroll_; }

    bool touchDown(int x, int y) override;
    void touchMove(int x, int y) override;
    void touchUp() override;
    void close() override { playing_ = false; }   // closing the application stops the music; leaving it (home, back) does not
    void tick(double now, double dt) override;
    void draw(const Canvas& canvas, const Fonts& fonts, double time) const override;

private:
    bool playing_{false};
    int track_{0};
    double scroll_{0.0};   // the list's scroll offset in pixels
    Spectrum target_{};    // the latest levels from the sound
    Spectrum bars_{};      // what is drawn: follows target_ up at once and down smoothly
    bool hasTrack_{false};
    std::string title_;
    int seconds_{0};
    std::string format_;
    int dragStartY_{0};    // a drag in the list
    bool dragMoved_{false};
    double dragStartScroll_{0.0};
};

}  // namespace sdv::ui
#endif
