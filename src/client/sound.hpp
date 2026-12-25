#pragma once
#include "world.hpp"
#include <memory>
namespace skybox {
class Sound {
    struct Mixer;
    std::unique_ptr<Mixer> mixer;
    double stepPhase = 0, wind = 0;
    unsigned step = 0;
    void play(int id, float gain, float pitch = 1.f, float pan = 0, float cutoff = 1);

public:
    Sound();
    ~Sound();
    void start(bool muted);
    void ambience(double dt, bool active, bool underwater);
    void movement(const Body& before, const Body& after, const Planet&, const Blocks&, bool sprint);
    void edit(bool placed, double metres);
    void thunder(double distance, double pan, uint32_t seed);
    bool ready() const;
};
} // namespace skybox
