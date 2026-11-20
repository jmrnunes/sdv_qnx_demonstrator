/* What every application of the infotainment (music, attitude, the placeholders) has to offer to the shell that hosts it (C++17,
 * docs/studies/S12). The shell owns the constant column, the bar and the list of open applications; an application owns what is
 * shown in the main area and what a touch there does. */
#ifndef SDV_GUEST_APPLICATION_HPP
#define SDV_GUEST_APPLICATION_HPP
#include "../common/canvas.hpp"
#include "fonts.hpp"

namespace sdv::ui {

class Application {
public:
    Application() = default;
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;
    virtual ~Application() = default;

    /* A finger went down at x, y in the main area. Returns true if the application wants the moves and the lift that follow. */
    virtual bool touchDown(int x, int y) = 0;
    virtual void touchMove(int x, int y) = 0;
    virtual void touchUp() = 0;

    /* The application was closed from the list of open applications (not merely left): stop whatever it does in the background. */
    virtual void close() {}

    /* Advance the animations: `now` seconds since the program started, `dt` seconds since the last call. Called every frame, shown or not. */
    virtual void tick(double now, double dt) = 0;

    /* Draw the application into the main area of a canvas that already holds the static picture. */
    virtual void draw(const Canvas& canvas, const Fonts& fonts, double time) const = 0;
};

}  // namespace sdv::ui
#endif
