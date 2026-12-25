#pragma once
#include "ui.hpp"
#include "environment.hpp"
#include "furniture.hpp"
namespace skybox {
struct View {
    Body body;
    double yaw = 0, pitch = -.105;
    Vec cameraOffset{};
    Vec pivot() const { return body.eye()-body.axes.y*self.eyeDrop(); }
    Vec eye() const { return pivot() + cameraOffset; }
    Visitor self{};
    Forecasts fronts;
    std::vector<Strike> flashes;
    Hit hit;
    double fade = 0, seconds = 0;
    std::vector<Visitor> visitors;
};
class Renderer {
    gl::Program sky, scene, depth, overlay, finish, tags, particles, bolt;
    GLuint target = 0, screen[2]{};
    int width = 0, height = 0;
    void resize(int w, int h);
    gl::Shadow shadows[2][2], shelter, travelerShadow, canopy;
    int shadowIndex = 0;
    bool shadowBlend = false;
    Vec shadowDirs[2];
    gl::Geometry terrain, objects, preview, people, arcs;
    Mesh avatars;
    Vec sun{}, lightX{}, lightY{}, air{}, weather{};
    double clock = 0, lastLight = -1;
    GLuint emptyVAO = 0, noiseMap = 0, foliageMap = 0, cloudMap = 0, groundMap = 0, rockMap = 0;
    std::array<gl::Geometry, materialCount> screens;
    std::array<int, 8> screenLights{};
    Chart chart{};
    Vec lastCenter{}, shadowFocus{};
    std::vector<Vec> modelNormals;
    bool dirty = true;
    Planet planet;
    std::future<Landscape> job;
    void accept(Landscape&& result, const Blocks& blocks);
    void lighting(const gl::Program& program);
    void project(const gl::Program&, const View&, double aspect);

public:
    Ui ui;
    Furniture furniture;
    Block editing{};
    std::vector<Vec> model;
    Renderer();
    ~Renderer();
    void reset(const Planet&, const Body&, const Blocks&);
    void changed(const Blocks&);
    void environment(const Planet& p) {
        planet.hour = p.hour;
        planet.dayMinutes = p.dayMinutes;
        planet.weather = p.weather;
        planet.tile = p.tile;
        dirty = true;
    }
    void reloadModels(const Planet& p, const Blocks&);
    void draw(const View&, const Blocks&, int width, int height, const UiState& state);
};
} // namespace skybox
