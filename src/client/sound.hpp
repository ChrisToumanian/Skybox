#pragma once
#include "world.hpp"
#include <memory>
namespace skybox {
struct WildlifeView;
class Sound {
    struct Mixer;
    struct Input;
    std::unique_ptr<Mixer> mixer;
    std::unique_ptr<Input> input;
    bool mutedOutput = false;
    double stepPhase = 0, wind = 0, windRate = 1, rainLevel = 0, weatherTime = 0, hiss = 0, balance = 0;
    double weatherCutoff = 1.;
    unsigned step = 0;
    void play(int id, float gain, float pitch = 1.f, float pan = 0, float cutoff = 1);

public:
    Sound();
    ~Sound();
    void start(bool muted);
    static std::vector<std::string> devices(bool mic);
    bool selectOutput(const std::string& name);
    bool microphone(const std::string& name, bool enable);
    bool capturing() const;
    std::vector<std::string> capture();
    bool hear(const std::string& name, const std::string& packet, float gain, float pan);
    void silenceVoices();
    static std::string voiceProbe();
    static bool supportsMicrophone(const std::string& name);
    void ambience(double dt, bool active, bool underwater, double dust, double gust, bool sheltered, double rain);
    void motor(double dt, bool active, const Body& driver, int throttle, bool handbrake);
    void horn(Vec point);
    void wildlife(const WildlifeView&, double clock);
    void television(double dt, bool active, bool underwater, Vec listener, Vec right, const Blocks&);
    double receiverLevel() const { return hiss; }
    void movement(const Body& before, const Body& after, const Planet&, const Blocks&, bool sprint);
    void edit(bool placed, double metres);
    void thunder(double distance, double pan, uint32_t seed, bool closedCabin);
    bool ready() const;
};
} // namespace skybox
