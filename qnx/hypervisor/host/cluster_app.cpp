/* Instrument cluster for the QNX host (docs/studies/S06, S08, S12; C++17): draws the cluster scene (ui/cluster/cluster_scene.hpp) in a
 * Screen window with random data.
 *   cluster_app <display-index> <seconds, 0 = for ever>        (display index as Screen lists it: 0 = 10.1 inch, 1 = 7 inch)
 * The data is a random walk, not a vehicle (except the temperature bar, which shows the real processor temperature): speed eases towards
 * random targets, the motor rpm follows the speed (the gearbox is not modelled), the battery drains, the motor warms and cools, the gear
 * and the warning lights change now and then, the turn signals blink, and the message in the panel follows the state. The static part of
 * the picture is drawn once; every frame copies it and draws the changing parts on top. Prints the frame rate and the render time every 2 s. */
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <string>
#include <string_view>
#include <vector>

#include "../ui/cluster/cluster_scene.hpp"
#include "../ui/common/parse.hpp"
#include "live_source.hpp"
#include "screen_window.hpp"

namespace {

using sdv::cluster::ClusterScene;
using sdv::cluster::ClusterState;

double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

/* The processor temperature in degrees C from /tmp/soc_temp (written by host/demo.sh from `vcgencmd measure_temp`, a line like
 * temp=64.7'C); -1 if the file is missing or unreadable. */
double readSocTemp()
{
    std::ifstream in("/tmp/soc_temp");
    std::string line;
    if (!std::getline(in, line)) {
        return -1.0;
    }
    constexpr std::string_view key = "temp=";
    if (line.compare(0, key.size(), key) != 0) {
        return -1.0;
    }
    const std::size_t end = line.find('\'', key.size());   // the line is like temp=64.7'C
    double v = -1.0;
    return sdv::ui::parseDouble(std::string_view(line).substr(key.size(), end - key.size()), v) ? v : -1.0;
}

/* The random walk that stands in for the vehicle. */
class Simulation {
public:
    explicit Simulation(double start) noexcept : start_(start), nextGear_(start + 3.0), nextLights_(start + 2.0), nextTarget_(start) { state_.batteryPct = 90.0; state_.gear = 'P'; state_.linkOk = true; state_.socTempC = -1.0; state_.message = "READY"; }

    const ClusterState& state() const noexcept { return state_; }

    void step(double t, double dt)
    {
        ClusterState& s = state_;
        if (t > nextGear_) {
            static constexpr std::array<char, 4> gears{{'P', 'R', 'N', 'D'}};
            s.gear = gears[static_cast<std::size_t>(random() * 4.0) % 4U];
            if (random() < 0.7) {
                s.gear = 'D';
            }
            nextGear_ = t + 2.0 + (4.0 * random());
        }
        if (t > nextLights_) {
            s.absOn = random() < 0.2;
            s.obstacleOn = random() < 0.2;
            s.faultOn = random() < 0.1;
            s.brakeOn = random() < 0.25;
            s.batteryWarn = s.batteryPct < 20.0;
            s.linkOk = random() < 0.9;
            const double m = random();   // off, low or high, one at a time
            s.lowBeamOn = m < 0.7;
            s.highBeamOn = (m >= 0.7) && (m < 0.9);
            nextLights_ = t + 1.0 + (3.0 * random());
        }
        if (t > nextTarget_) {
            target_ = (s.gear == 'D') ? (240.0 * random()) : 0.0;
            nextTarget_ = t + 2.0 + (3.0 * random());
        }
        s.speedKmh += (target_ - s.speedKmh) * (1.0 - std::exp(-dt * 0.8));   // ease towards the target
        const double accel = (dt > 0.0) ? ((s.speedKmh - lastSpeed_) / dt) : 0.0;
        lastSpeed_ = s.speedKmh;
        const double r = 700.0 + (s.speedKmh * 24.0) + ((accel > 0.0) ? (accel * 40.0) : 0.0);
        s.rpm += (r - s.rpm) * (1.0 - std::exp(-dt * 4.0));
        s.rpm = std::min(s.rpm, 8000.0);
        s.batteryPct -= dt * 0.15;
        if (s.batteryPct < 5.0) {
            s.batteryPct = 100.0;
        }
        s.rangeKm = s.batteryPct * 3.8;
        if (t > nextTemp_) {   // the supervisor keeps this file up to date
            s.socTempC = readSocTemp();
            nextTemp_ = t + 2.0;
        }
        s.tripKm += (s.speedKmh / 3600.0) * dt;
        if (s.obstacleOn) {
            s.message = "OBSTACLE AHEAD";
        } else if (s.brakeOn) {
            s.message = "BRAKING";
        } else if (s.faultOn) {
            s.message = "CHECK SYSTEM";
        } else if (s.speedKmh < 2.0) {
            s.message = "READY";
        } else {
            s.message = "DRIVING";
        }
        const bool blink = (static_cast<int>((t - start_) * 3.0) % 2) != 0;
        const double phase = std::fmod(t - start_, 14.0);
        s.turnLeft = blink && (phase < 5.0);
        s.turnRight = blink && (phase > 8.0) && (phase < 13.0);
        ++s.frame;
    }

private:
    double random() { return uniform_(engine_); }

    ClusterState state_{};
    std::mt19937 engine_{12345U};
    std::uniform_real_distribution<double> uniform_{0.0, 1.0};
    double start_;
    double nextGear_;
    double nextLights_;
    double nextTarget_;
    double nextTemp_{0.0};
    double target_{0.0};
    double lastSpeed_{0.0};
};

bool parseArguments(int argc, char** argv, int& display, double& seconds, bool& live)
{
    live = (argc == 4) && (std::string_view(argv[3]) == "live");
    if ((argc != 3) && !live) {
        return false;
    }
    return sdv::ui::parseInteger(std::string_view(argv[1]), display) && sdv::ui::parseDouble(std::string_view(argv[2]), seconds);
}

}  // namespace

int main(int argc, char** argv)
{
    int display = 0;
    double seconds = 0.0;
    bool live = false;
    if (!parseArguments(argc, argv, display, seconds, live)) {
        std::cerr << "usage: " << argv[0] << " display-index seconds [live]\n";
        return 2;
    }
    sdv::host::ScreenWindow window;
    if (!window.open(display, sdv::cluster::kWidth, sdv::cluster::kHeight)) {
        return 1;
    }

    const std::size_t pixelCount = static_cast<std::size_t>(sdv::cluster::kWidth) * static_cast<std::size_t>(sdv::cluster::kHeight);
    std::vector<std::uint32_t> background(pixelCount);   // drawn here, then copied: Screen's buffer is slow to read
    std::vector<std::uint32_t> back(pixelCount);
    const sdv::ui::Canvas backgroundCanvas(background.data(), sdv::cluster::kWidth, sdv::cluster::kHeight, sdv::cluster::kWidth);
    const sdv::ui::Canvas canvas(back.data(), sdv::cluster::kWidth, sdv::cluster::kHeight, sdv::cluster::kWidth);
    ClusterScene scene;
    const double b0 = now();
    if (!scene.init()) {
        std::cerr << "a font could not be baked\n";
        return 1;
    }
    scene.drawBackground(backgroundCanvas);
    std::cout << "background drawn in " << std::fixed << std::setprecision(0) << (1000.0 * (now() - b0)) << " ms" << std::endl;

    sdv::host::LiveSource liveSource;   // `live`: the data is what the safety core publishes, not the random walk
    if (live && !liveSource.open()) {
        return 1;
    }
    const double t0 = now();
    Simulation simulation(t0);
    ClusterState liveState{};
    double tPrev = t0;
    double tLog = t0;
    double renderTime = 0.0;
    double postTime = 0.0;
    int frames = 0;
    while ((seconds <= 0.0) || ((now() - t0) < seconds)) {
        const double t = now();
        if (live) {
            liveState = liveSource.update(t - tPrev, readSocTemp());
        } else {
            simulation.step(t, t - tPrev);
        }
        tPrev = t;
        const double r0 = now();
        std::copy(background.begin(), background.end(), back.begin());
        scene.draw(canvas, live ? liveState : simulation.state());
        renderTime += now() - r0;
        const double p0 = now();
        if (!window.post(back.data(), sdv::cluster::kWidth)) {
            return 1;
        }
        postTime += now() - p0;
        ++frames;
        if ((t - tLog) >= 2.0) {
            const ClusterState& s = live ? liveState : simulation.state();
            std::cout << "cluster " << std::fixed << std::setprecision(1) << (static_cast<double>(frames) / (t - tLog)) << " fps, render " << std::setprecision(2)
                      << (1000.0 * renderTime / frames) << " ms, copy and post " << (1000.0 * postTime / frames) << " ms, speed " << std::setprecision(0) << s.speedKmh
                      << ", gear " << s.gear << std::endl;
            tLog = t;
            frames = 0;
            renderTime = 0.0;
            postTime = 0.0;
        }
    }
    return 0;
}
