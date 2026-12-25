#pragma once
#include "net.hpp"

namespace skybox {
struct Plugins {
    Planet planet;
    int port = 25565, maxPlayers = 16;
    std::string bind, tool, triangles, starter, palette = "255 255 255";
    bool enabled = false;
    double size = 1, reach = 7;

    Plugins();
    ~Plugins();
    std::string adminNames();
    std::string scanAssets();
    std::string payload(int slot);
    std::string action(uint32_t player, int key, size_t count, const Hit& h, int material, int glow = -1);

private:
    HMODULE dll = nullptr;
    std::string run(const std::string& expression);
};
} // namespace skybox
