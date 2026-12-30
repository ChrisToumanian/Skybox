#pragma once
#include "net.hpp"

namespace skybox {
struct AssetHost {
    Planet planet, homeDefaults;
    int port = 25565, maxPlayers = 16;
    std::string bind, tool, triangles, palette = "255 255 255";
    bool allowClear = true, enabled = false, allowFlight = false, allowTeleport = true;
    double size = 1, reach = 7;

    AssetHost();
    ~AssetHost();
    std::string adminNames();
    bool updateAdmin(const std::string& username, bool grant);
    bool setTeleport(bool allow);
    void permissions();
    std::string scanAssets();
    std::string diagnostics();
    std::string name, critters, growth;
    bool saveSeed(uint32_t current, uint32_t next, const std::string& newName, int radius = 0, int allBiomes = -1);
    double range(int material) const { return (material < tv || building(material)) ? reach : 7.; }
    double cell(int material) const { return !structural(material) && (material < tv || building(material)) ? size : 1.; }
    std::string payload(int slot, bool icon = false);
    std::string action(uint32_t player, int key, size_t count, const Hit& h, int material, int glow = -1, bool restoring = false);

private:
    HMODULE dll = nullptr;
    std::string run(const std::string& expression);
};
} // namespace skybox
