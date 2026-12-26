#include "client/textures.hpp"
#include "client/model_shade.hpp"
#include "client/wheels.hpp"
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
static void checkModelShade() {
    using namespace skybox;
    Mesh m;
    auto tile=[&](float h,float part) {
        const auto base=uint32_t(m.vertices.size());
        for (int z:{-1,1}) for (int x:{-1,1})
            m.vertices.push_back({{x*.48,h,z*.48},{0,1,0},{4.6,part,0},{}});
        for (int index:{0,2,1,1,2,3}) m.indices.push_back(base+index);
    };
    tile(0,6);
    tile(.07f,10);
    shadeModel(m);
    if (m.vertices[0].material.z<=0 || m.vertices[4].material.z>0)
        throw std::runtime_error("model occlusion did not distinguish shelf and top");
    for (auto& v:m.vertices) v.material.z=0;
    for (int i=4;i<8;++i) m.vertices[i].material.y=0;
    shadeModel(m);
    if (m.vertices[0].material.z!=0) throw std::runtime_error("glass blocked ambient light");
}
int main() {
    try {
        checkModelShade();
        for (int input : {-1,1}) for (double travel : {-.1,.1}) {
            using namespace skybox;
            Frame before, after;
            after.z=unit(Vec{-input*travel*.18,0,1});
            for (double lock : {frontLock(input,0.),frontLock(input,travel*60.),
                                rollingLock(before,after,travel,2.8)}) {
                const Vec nose=tyreRotation({0,0,1},0.,lock);
                if (nose.x*input>=0. || nose.z<=0.) throw std::runtime_error("reversed steering");
            }
            if (tyreRotation({0,-1,0},travel,0.).z*travel>=0.)
                throw std::runtime_error("backwards tread rotation");
        }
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
