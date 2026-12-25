#pragma once
#include "gl.hpp"
namespace skybox {
// Both meshes and all screen frames are shared across every instance.
class Furniture {
    Mesh television, table;
    GLuint maps[2]{};
    std::vector<Vec> light;

public:
    void load();
    ~Furniture();
    void add(Mesh&, const Chart&, const Block&) const;
    void bind(const gl::Program&, double seconds) const;
};
} // namespace skybox
