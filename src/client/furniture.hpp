#pragma once
#include "gl.hpp"

namespace skybox {
GLuint loadCoatMaps(bool aquatic=false);
GLuint loadGroundMaps();
// One GPU copy of each model, texture and animation per session, independent
// of how many instances of the object have been placed in the world.
class Furniture {
    struct Model {
        Mesh mesh, distant;
        size_t steeringIndices=0;
        size_t authoredIndices=0;
        Vec emitter{};
        bool fixture=false, baked=false;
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
    std::pair<size_t,size_t> meshSize(int slot, bool distantMesh) const {
        const auto& model=models[slot];
        if (!model) return {96,324};
        const auto& mesh=distantMesh ? model->distant : model->mesh;
        return {mesh.vertices.size(),mesh.indices.size()};
    }
    const Vec* emitter(int slot) const {
        return models[slot] && models[slot]->fixture ? &models[slot]->emitter : nullptr;
    }
    static bool distant(int slot, double metres) {
        if (foliage(slot)) return metres > (assets[slot].half.y > 1. ? 48. : 24.);
        if (slot <= litTable || slot >= materialCount || !assets[slot].city) return false;
        if (automobile(slot)) return metres > 80.;
        return assets[slot].kind == 22 && metres > 160.;
    }
    void add(Mesh&, const Chart&, const Block&, bool distantPlant = false,
             double rollDistance = 0., double steering = 0., const std::array<double,4>* doors = nullptr,
             double opening = -1., double cockpitSpeed = -1.,
             const std::array<double,4>* travel = nullptr) const;
    Vec lightAt(int slot, double seconds) const;
    void bind(const gl::Program&, double seconds, int slot = -1) const;
};
} // namespace skybox
