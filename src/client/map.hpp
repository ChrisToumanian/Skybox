#pragma once
#include "world.hpp"

namespace skybox::cartography {
constexpr int width = 1024, height = 512;
struct RegionImage {
    double x = .5, y = .5, zoom = 1.;
    std::vector<uint32_t> pixels;
};
// Equal angles in longitude and latitude. The two columns at the date
// line are neighbors for both relief and panning.
inline RegionImage make(Planet planet, double cx, double cy, double zoom) {
    constexpr double pi = 3.141592653589793;
    std::vector<Sample> data(width * height);
    for (int y = 0; y < height; ++y) {
        double theta = (cy + ((y + .5) / height - .5) / zoom) * pi;
        for (int x = 0; x < width; ++x) {
            double lon = (cx - .5 + ((x + .5) / width - .5) / zoom) * 2 * pi;
            data[y * width + x] =
                sample(planet, {sin(theta) * cos(lon), cos(theta), sin(theta) * sin(lon)});
        }
    }
    auto at = [&](int x, int y) {
        int column = zoom == 1 ? (x + width) % width : std::clamp(x, 0, width - 1);
        return data[std::clamp(y, 0, height - 1) * width + column].height;
    };
    auto blend = [](Vec a, Vec b, double f) { return a + (b - a) * f; };
    std::vector<uint32_t> pixels(width * height);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            auto s = data[y * width + x];
            double h = s.height;
            Vec color;
            if (planet.ocean && h <= 0.) {
                color = blend({66, 137, 146}, {30, 64, 91}, smooth(.5, 64., -h));
                color = blend(color, {137, 196, 189}, .78 * smooth(-6., 0., h));
                if (s.river>0) color=blend(color,{44,134,166},s.river);
            } else {
                color = blend({213, 159, 106}, {231, 198, 147}, .88 - .56 * s.rock);
                color = blend(color, {161, 177, 107}, smooth(.29, .52, s.moisture));
                color = blend(color, {61, 120, 96}, smooth(.52, .76, s.moisture));
                color = blend(color, {104, 135, 132}, 1. - smooth(.19, .41, s.heat));
                color =
                    blend(color, {233, 234, 221}, (1. - smooth(.18, .38, s.heat)) * smooth(40, 110, h));
                color = blend(color, {248, 206, 133}, s.dune);
                if (planet.ocean)
                    color = blend({243, 221, 172}, color, smooth(0., 5., h));
                double slope = (at(x + 1, y) - at(x - 1, y)) * .8 + (at(x, y + 1) - at(x, y - 1));
                color = color * (1. + .205 * tanh(slope * .021));
            }
            auto channel = [](double c) { return uint32_t(std::clamp(c, 0., 255.)); };
            pixels[y * width + x] =
                0xff000000u | (channel(color.x) << 16) | (channel(color.y) << 8) | channel(color.z);
        }
    return {cx, cy, zoom, std::move(pixels)};
}
} // namespace skybox::cartography
