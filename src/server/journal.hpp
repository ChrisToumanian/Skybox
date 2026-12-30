#pragma once
#include "net.hpp"
#include <map>
#include <optional>
#include <fstream>
#include <iostream>
namespace skybox {
inline std::string worldName(const Planet& p) {
    const bool ranges=p.largeWorld() && p.climate && p.basin && !p.regional && !p.earlyRelief;
    const char* suffix = ranges ? (p.basinRanges() ? "-ranges3" : p.groupedRanges() ? "-ranges2" : p.weathered ? "-ranges1" : "-ranges") :
                         p.basin ? (p.regional ? "-basin" : p.earlyRelief ? "-relief" :
                                    p.weathered ? "-relief3" : "-relief2") :
                         !p.ocean ? "" : p.climate ? "-climate" :
                         p.continents ? "-continents" : "-coast";
    // Preserve the exact old home keys. An orbit slot is local to a particular
    // system, even when another system happens to generate the same child size.
    std::string key=p.allBiomes ? "" : "regional-";
    if (p.bodyIndex)
        key+="system-"+std::to_string(p.systemSeed)+"-"+std::to_string(int(p.homeRadius))+
             "-body-"+std::to_string(p.bodyIndex)+"-";
    return key+std::to_string(p.seed) + "-" + std::to_string(int(p.radius)) + suffix;
}
// Select legacy geography per save, including when switching back to a
// visited seed. Existing structures and character positions stay anchored.
inline Planet savedTerrain(Planet p) {
    if (p.bodyIndex || !p.allBiomes) return p;
    p.oldGroupedRanges=p.legacyRanges=false;
    p.continents = true;
    const bool newRelief=p.basin && p.climate;
    const bool weathered=newRelief && p.weathered;
    p.basin=p.regional=p.earlyRelief=p.weathered=false;
    if (!p.ocean) { p.climate=false; return p; }
    auto exists = [](const Planet& world) {
        auto base = fs::path("data") / worldName(world);
        return fs::exists(base.string()+".owb") || fs::exists(base.string()+".places") ||
               fs::exists(base.string()+".terrain");
    };
    const bool requested=p.climate;
    p.climate=true;
    if (exists(p)) return p;
    p.climate=false;
    if (exists(p)) return p;
    p.continents=false;
    if (exists(p)) return p;
    p.continents=true;
    // A config change must never move a previously visited world onto a
    // different surface. Only new seeds take the configured defaults.
    p.climate=p.basin=p.regional=true;
    if (exists(p)) return p;
    p.regional=false;
    p.earlyRelief=true;
    if (exists(p)) return p;
    p.earlyRelief=false;
    if (exists(p)) return p;
    p.weathered=true;
    if (exists(p)) return p;
    if (p.largeWorld()) {
        p.oldGroupedRanges=true;
        if (exists(p)) return p;
        p.oldGroupedRanges=false;
        p.legacyRanges=true;
        if (exists(p)) return p;
        p.legacyRanges=false;
    }
    p.weathered=weathered;
    p.basin=newRelief;
    p.climate=requested;
    return p;
}
class Journal {
    fs::path path;
    std::map<std::string, Body> players;
    bool dirty = false;
    // Public destinations are independent of legacy SAVE/GO landmarks.
    // Only ASCII names pass travelName, so case folding is unambiguous.
    struct PinLess {
        bool operator()(const std::string& a, const std::string& b) const {
            return _stricmp(a.c_str(),b.c_str()) < 0;
        }
    };

public:
    std::map<std::string, Body> landmarks;
    std::map<std::string, Body, PinLess> teleports;
    std::optional<Body> spawnPoint;
    void load(const Planet& p, bool destinationsOnly=false) {
        path = fs::path("data") / (worldName(p) + ".places");
        if (!fs::exists(path))
            return;
        std::ifstream file(path);
        if (!file) throw std::runtime_error("Cannot read " + path.string());
        std::string row;
        while (std::getline(file, row)) {
            std::istringstream in(row);
            char kind{};
            std::string name;
            Vec foot, east;
            in >> kind;
            if (destinationsOnly && kind!='T' && kind!='S') continue;
            if (kind == 'T') in >> std::quoted(name);
            else in >> name;
            bool valid = kind == 'T'
                ? !name.empty() && travelName(name)==name && _stricmp(name.c_str(),"Spawn")!=0 &&
                  teleports.size()<maxTravelPins && !teleports.count(name)
                : (kind == 'P' || kind == 'L' || kind == 'S') && validName(name);
            if (!valid || !(in >> foot >> east) ||
                !(fabs(foot.length() - p.radius) < p.altitudeLimit()) || !(fabs(east.length() - 1) < .001) ||
                fabs(dot(unit(foot), east)) > .001)
                throw std::runtime_error("Invalid location in " + path.string());
            Body site{orient(unit(foot),east),foot};
            if (kind == 'S') spawnPoint=site;
            else if (kind == 'T') teleports.emplace(name,site);
            else (kind == 'P' ? players : landmarks)[name]=site;
        }
    }
    void ensureSpawn(const Planet& planet) {
        // Older saves have no S row until an admin uses /setspawn. A
        // seed-derived entry is identical for a preview and the live world.
        // Do not write a preview journal: it omits private player positions.
        if (!spawnPoint) spawnPoint=spawn(planet,hash32(planet.seed^0xc51e7a91u)|1u,{});
    }
    void remember(const std::string& name, const Body& b) {
        if (name.empty())
            return;
        auto& old = players[name];
        if ((old.foot - b.foot).length2() > .000001) {
            old = b;
            dirty = true;
        }
    }
    bool restore(const std::string& name, Body& b) const {
        auto i = players.find(name);
        if (i == players.end())
            return false;
        b = i->second;
        return true;
    }
    bool flush() {
        if (!dirty)
            return true;
        auto temp = path;
        temp += ".tmp";
        std::ofstream out(temp);
        out << std::setprecision(17);
        if (spawnPoint)
            out << "S Spawn " << spawnPoint->foot << ' ' << spawnPoint->axes.x << '\n';
        for (auto& [name, b] : players)
            out << "P " << name << ' ' << b.foot << ' ' << b.axes.x << '\n';
        for (auto& [name, b] : landmarks)
            out << "L " << name << ' ' << b.foot << ' ' << b.axes.x << '\n';
        for (auto& [name, b] : teleports)
            out << "T " << std::quoted(name) << ' ' << b.foot << ' ' << b.axes.x << '\n';
        out.close();
        if (out &&
            MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            dirty = false;
        else
            std::cerr << "Could not save player locations.\n";
        return !dirty;
    }
    bool setSpawn(const Body& site) {
        auto old=spawnPoint;
        spawnPoint=site;
        dirty=true;
        if (flush()) return true;
        spawnPoint=old;
        return false;
    }
    bool setTeleport(const std::string& name, const Body& site) {
        if (!teleports.emplace(name,site).second) return false;
        dirty = true;
        if (flush()) return true;
        teleports.erase(name);
        return false;
    }
    bool mark(const std::string& name, const Body& b) {
        if (landmarks.size() >= 32 || landmarks.count(name))
            return false;
        landmarks[name] = b;
        dirty = true;
        flush();
        if (dirty)
            landmarks.erase(name);
        return !dirty;
    }
};
} // namespace skybox
