#pragma once
#include <vector>
#include <cstdint>
namespace ow::textures {
// Seamless lookup maps generated once when the client starts.
constexpr int size = 512;
std::vector<uint8_t> clouds(); // RG: height and fine erosion
std::vector<uint8_t> ground(); // RGBA: slope X/Z, pigment, grit
} // namespace ow::textures
