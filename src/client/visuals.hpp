#pragma once
#include "furniture.hpp"

#include <string_view>

namespace skybox {
std::string assetDigest(std::string_view data);
// The client understands a fixed binary layout only. No archive members,
// scripts, server-defined paths or code are ever written to the client.
class Visuals {
    std::array<std::string, materialCount> parts;
    std::array<bool, materialCount> requested{};
    fs::path folder;
    fs::path cached(const Asset&) const;
    bool accept(Furniture&, int slot, const std::string& data, bool cache);
public:
    bool open(const std::string& world);
    void cacheIcon(const std::string& png) const;
    int chunk = 0;
    size_t remaining = 0;
    bool announce(Furniture&, std::istream&, int& slot);
    void need(Channel&, Furniture&, int slot);
    bool begin(std::istream&);
    bool consume(Channel&, Furniture&);
};
} // namespace skybox
