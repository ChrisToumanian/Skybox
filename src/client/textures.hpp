#pragma once
#include <vector>
#include <cstdint>
namespace skybox::textures {
// Seamless lookup maps generated once when the client starts.
constexpr int size = 512;
std::vector<uint8_t> clouds(); // RG: height and fine erosion
std::vector<uint8_t> ground(); // RGBA: slope X/Z, pigment, grit
std::vector<uint8_t> moss();   // RGBA: slope X/Z, cushion height, fallen leaves
std::vector<uint8_t> strata(); // RGBA: slope, mineral tint and joints
} // namespace skybox::textures
