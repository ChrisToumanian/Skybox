#pragma once
#include "mesh.hpp"

namespace skybox {
void addLight(Mesh&, const Chart&, const Block&);
std::vector<Vec> smoothModel(const std::vector<Vec>&);
void addImported(Mesh&, const Chart&, const Block&, const std::vector<Vec>&, const std::vector<Vec>&);
void traveler(Mesh&, const Chart&, const Visitor&, bool lowDetail = false);
} // namespace skybox
