#pragma once
#include "furniture.hpp"

namespace skybox {
// The client understands a fixed binary layout only. No archive members,
// scripts, server-defined paths or code are ever written to the client.
class Visuals {
    std::array<std::string, materialCount> parts;
    bool accept(Furniture&, int slot, const std::string& data, bool cache);
public:
    int chunk = 0;
    size_t remaining = 0;
    bool announce(Channel&, Furniture&, std::istream&, int& slot);
    bool begin(std::istream&);
    bool consume(Channel&, Furniture&);
};
} // namespace skybox
