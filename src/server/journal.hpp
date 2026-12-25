#pragma once
#include "net.hpp"
#include <map>
#include <fstream>
#include <iostream>
namespace skybox {
inline std::string worldName(const Planet& p) {
    return std::to_string(p.seed) + "-" + std::to_string(int(p.radius)) + (p.ocean ? "-coast" : "");
}
class Journal {
    fs::path path;
    std::map<std::string, Body> players;
    bool dirty = false;

public:
    std::map<std::string, Body> landmarks;
    void load(const Planet& p) {
        path = fs::path("data") / (worldName(p) + ".places");
        if (!fs::exists(path))
            return;
        std::ifstream file(path);
        std::string row;
        while (std::getline(file, row)) {
            std::istringstream in(row);
            char kind;
            std::string name;
            Vec foot, east;
            if (!(in >> kind >> name >> foot >> east) || !validName(name) ||
                !(fabs(foot.length() - p.radius) < 500) || !(fabs(east.length() - 1) < .001) ||
                fabs(dot(unit(foot), east)) > .001 || (kind != 'P' && kind != 'L'))
                throw std::runtime_error("Invalid location in " + path.string());
            (kind == 'P' ? players : landmarks)[name] = {orient(unit(foot), east), foot};
        }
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
        for (auto& [name, b] : players)
            out << "P " << name << ' ' << b.foot << ' ' << b.axes.x << '\n';
        for (auto& [name, b] : landmarks)
            out << "L " << name << ' ' << b.foot << ' ' << b.axes.x << '\n';
        out.close();
        if (out &&
            MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            dirty = false;
        else
            std::cerr << "Could not save player locations.\n";
        return !dirty;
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
