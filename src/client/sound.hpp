#pragma once
#include "world.hpp"
#include <memory>
namespace skybox {
class Sound {
    struct Mixer;
    std::unique_ptr<Mixer> mixer;
    double stepPhase = 0, wind = 0;
    unsigned step = 0;
    void play(int id, float gain, float pitch = 1.f);

public:
    Sound();
    ~Sound();
    void start(bool muted);
    void ambience(double dt, bool active, bool underwater);
    void movement(const Body& before, const Body& after, const Planet&, const Blocks&, bool sprint);
    void edit(bool placed, double metres);
    bool ready() const;
};
} // namespace skybox
