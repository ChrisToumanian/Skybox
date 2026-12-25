#pragma once
#include "gl.hpp"

namespace skybox {
// One GPU copy of each model, texture and animation per session, independent
// of how many instances of the object have been placed in the world.
class Furniture {
    struct Model {
        Mesh mesh, distant;
        GLuint maps[2]{};
        std::vector<Vec> light;
        std::vector<double> ends;
        ~Model();
        int frame(double seconds) const;
    };
    std::array<std::unique_ptr<Model>, materialCount> models;

public:
    void clear() { for (auto& model : models) model.reset(); }
    void erase(int slot) { models[slot].reset(); }
    bool load(int slot, const std::string& bytes);
    static bool distant(int slot, double metres) {
        return foliage(slot) && metres > (assets[slot].half.y > 1. ? 48. : 24.);
    }
    void add(Mesh&, const Chart&, const Block&, bool distantPlant = false) const;
    Vec lightAt(int slot, double seconds) const;
    void bind(const gl::Program&, double seconds, int slot = -1) const;
};
} // namespace skybox
