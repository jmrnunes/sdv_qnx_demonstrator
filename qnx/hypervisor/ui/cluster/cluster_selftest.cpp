/* Native self test of the cluster scene (run on the laptop; C++17, docs/studies/S12): draws it into a PPM file so that it can be looked at
 * without the Pi, and compared with the picture the C version drew.
 *   cluster_selftest out.ppm */
#include <cstdint>
#include <fstream>
#include <iostream>
#include <vector>

#include "cluster_scene.hpp"

int main(int argc, char** argv)
{
    using namespace sdv::cluster;
    if (argc < 2) {
        return 2;
    }
    std::vector<std::uint32_t> pixels(static_cast<std::size_t>(kWidth) * static_cast<std::size_t>(kHeight), 0U);
    const sdv::ui::Canvas canvas(pixels.data(), kWidth, kHeight, kWidth);
    ClusterScene scene;
    if (!scene.init()) {
        std::cerr << "cluster_selftest: a font could not be baked\n";
        return 1;
    }
    ClusterState s;
    s.speedKmh = 87.0;
    s.rpm = 3200.0;
    s.batteryPct = 64.0;
    s.rangeKm = 345.0;
    s.socTempC = 64.7;
    s.gear = 'D';
    s.obstacleOn = true;
    s.brakeOn = true;
    s.linkOk = true;
    s.lowBeamOn = true;
    s.highBeamOn = true;
    s.turnLeft = true;
    s.message = "OBSTACLE AHEAD";
    s.frame = 1234U;
    s.tripKm = 12.3;
    scene.drawBackground(canvas);
    scene.draw(canvas, s);

    std::ofstream out(argv[1], std::ios::binary);
    out << "P6\n" << kWidth << ' ' << kHeight << "\n255\n";
    for (const std::uint32_t p : pixels) {   // 0xAARRGGBB
        const char bytes[3] = {static_cast<char>((p >> 16U) & 255U), static_cast<char>((p >> 8U) & 255U), static_cast<char>(p & 255U)};
        out.write(bytes, 3);
    }
    return out.good() ? 0 : 1;
}
