#pragma once
#include "mesh.hpp"
namespace skybox::plants {
// The first eight materials and Spray use cutouts from the shared atlas.
enum Species {
    Spruce = 10,
    Fir,
    Frond,
    Meadow,
    Brush,
    Fern,
    Oats,
    Sedge,
    Blade,
    Kelp,
    Bark,
    PalmTrunk,
    Bloom,
    Pad,
    SedgeBlade,
    Crown,
    Spray,
    SmoothBark,
    AspenBark,
    JoshuaBark
};
void joshua(Mesh&, Vec base, double height, uint32_t seed, double distance);
enum class TreeForm { Aspen, Coastal, Oak };
void broadleaf(Mesh&, Vec base, double height, uint32_t seed, double distance, TreeForm form,
               double autumn);
constexpr int textureSize = 1024;
std::vector<uint8_t> foliageAtlas();
void tree(Mesh&, Vec base, double height, uint32_t seed, double distance, bool palm);
void shrub(Mesh&, Vec base, double radius, uint32_t seed, double distance, double moisture);
void grass(Mesh&, Vec base, double height, uint32_t seed, double distance, double patch, double moisture,
           bool sea);
} // namespace skybox::plants
