#pragma once
#include "world.hpp"
#include <future>
#include <memory>

namespace skybox {
struct Float3 {
    float x, y, z;
    Float3(double a = 0, double b = 0, double c = 0) : x(float(a)), y(float(b)), z(float(c)) {}
    Float3(Vec v) : Float3(v.x, v.y, v.z) {}
    operator Vec() const { return {x, y, z}; }
};
struct Vertex {
    Float3 pos, normal, material, uv;
    uint32_t paint = 0;
};
struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    void triangle(Vec a, Vec b, Vec c, Vec material);
};
// All GPU coordinates live in a nearby tangent frame, keeping depth and
// procedural texturing stable even on very large planets.
struct Chart {
    Frame axes;
    Vec origin;
    Vec toLocal(Vec point) const { return axes.local(point - origin); }
    Vec toWorld(Vec point) const { return origin + axes.world(point); }
};
struct Landscape {
    Chart chart;
    Vec center;
    Mesh terrain;
};
Landscape buildLandscape(Planet planet, Chart chart, Vec center);
void addBlock(Mesh&, const Chart&, const Block&, bool ghost = false);
} // namespace skybox
