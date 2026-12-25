#pragma once
#include "mesh.hpp"

namespace skybox {
void addLight(Mesh&, const Chart&, const Block&);
std::vector<Vec> smoothModel(const std::vector<Vec>&);
void addImported(Mesh&, const Chart&, const Block&, const std::vector<Vec>&, const std::vector<Vec>&);
struct HandLight {
    Vec lens{}, axis{};
    double power=0.;
};
HandLight traveler(Mesh&, const Chart&, const Visitor&, bool lowDetail = false);
HandLight firstPersonLight(Mesh&, const Visitor&, Vec eye, Vec right, Vec front);
Mesh studioGear(int slot, uint32_t wardrobe);
} // namespace skybox
