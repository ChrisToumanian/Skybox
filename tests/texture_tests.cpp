#include "client/textures.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace skybox::textures;

// All maps repeat. The value change where the edges meet should be
// comparable to the change between adjacent pixels inside the tile.
static void check(const std::vector<uint8_t>& map, int channels) {
    if (map.size() != size * size * channels)
        throw std::runtime_error("incorrect texture layout");
    for (int c = 0; c < channels; c++) {
        auto value = [&](int x, int y) { return int(map[(y * size + x) * channels + c]); };
        long long interior = 0, wrap = 0;
        for (int y = 0; y < size; ++y) {
            wrap +=
                std::abs(value(0, y) - value(size - 1, y)) + std::abs(value(y, 0) - value(y, size - 1));
            for (int x = 1; x < size; ++x) {
                interior +=
                    std::abs(value(x, y) - value(x - 1, y)) + std::abs(value(y, x) - value(y, x - 1));
            }
        }
        if (!interior || (size - 1) * wrap > 2 * interior)
            throw std::runtime_error("flat channel or seam in repeating texture");
    }
}
int main() {
    try {
        auto cloud = clouds(), soil = ground(), cliffs = strata();
        check(cloud, 2);
        check(soil, 4);
        check(cliffs, 4);
        if (cloud != clouds() || soil != ground() || cliffs != strata())
            throw std::runtime_error("procedural texture changed between runs");
        std::cout << "Cloud, ground and strata texture tests passed.\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
