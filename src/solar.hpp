#pragma once
#include "world.hpp"

namespace skybox {
// Slot zero is always home, one is its locked companion. Additions have
// independent salts so changes to one body's artwork never shuffle saves.
struct BodySpec {
    uint32_t seed=0;
    int radius=0, kind=0, biomes=0;
    double orbit=0., phase=0., inclination=0.;
    Vec tint{};
    std::string name(int slot) const {
        if (!slot) return "Home";
        if (slot==1) return kind==1 ? "Moon" : "Companion";
        return "Planet "+std::to_string(slot-1);
    }
};
struct SystemSpec {
    std::array<BodySpec,7> bodies{};
    int count=0, sunRadius=0;
};
inline SystemSpec systemSpec(const Planet& p) {
    const uint32_t seed=p.bodyIndex ? p.systemSeed : p.seed;
    const int home=int(p.bodyIndex ? p.homeRadius : p.radius);
    SystemSpec sys;
    sys.count=4+int(hash32(seed^0x10adeda1u)%4);
    auto size=[&](double r){return int(std::clamp(std::round(r),double(minPlanetRadius),double(maxNewRadius)));};
    sys.sunRadius=size(std::min(double(home)*9.,maxNewRadius*.9)*(1.+.11*hash32(seed^12345u)/4294967296.));
    const int gas=2+int(hash32(seed^0xaf043u)%(sys.count-2));
    constexpr double orbits[]={1.,0.,.58,1.48,.32,2.06,2.87};
    for(int i=0;i<sys.count;++i) {
        auto& b=sys.bodies[i];
        b.seed=i ? hash32(seed+0xa93fb175u*i) : seed;
        auto rnd=[&](unsigned k){return hash32(b.seed+k*0x9e3779b9u)/4294967296.;};
        // Sample within the bounds instead of clipping random draws. This
        // keeps tiny systems varied and avoids piles of identical giants.
        const double base=std::max(1500.,double(home));
        const double upper=std::min(sys.sunRadius*.98,base*(i==1 ? .64 : i==gas ? 2.63 : 1.37));
        const double lower=std::max(double(minPlanetRadius),
            std::min(upper*.72,base*(i==1 ? .22 : i==gas ? 1.15 : .35)));
        b.radius=i ? size(mix(lower,upper,rnd(1))) : home;
        b.orbit=i==1 ? 50.+18.*rnd(2) : 600.*orbits[i]*(i ? .94+.12*rnd(2) : 1.);
        b.phase=i ? rnd(3)*6.283185307 : 0.;
        b.inclination=i ? .2*rnd(4)-.1 : 0.;
        if (i==gas) {
            b.kind=2;
            // Muted ochre, warm ivory and ice giants are more common than
            // the saturated variants. Keep each hue coherent across belts.
            constexpr Vec gasPalette[]={
                {.93,.775,.604},{.90,.817,.683},{.84,.662,.546},{.94,.888,.775},
                {.72,.795,.818},{.65,.794,.808},{.78,.788,.745},{.70,.739,.82},
                {.89,.608,.387},{.365,.655,.921},{.44,.815,.784},{.744,.636,.867}
            };
            b.tint=gasPalette[int(rnd(5)*std::size(gasPalette))]+
                   Vec{.064*rnd(6)-.032,.072*rnd(7)-.036,.064*rnd(8)-.032};
        } else if ((i || !p.allBiomes) && rnd(8)<(i==1 ? .66 : .21)) {
            b.kind=1;
            b.biomes=(1<<int(Habitat::ColdDesert)) | (rnd(10)<.5 ? 1<<int(Habitat::Alpine) : 0);
            const double tone=rnd(6);
            b.tint={.76+.18*tone,.78,.9-.24*tone};
        } else {
            if(i || !p.allBiomes) {
                const int n=2+int(rnd(11)*7.);
                for(unsigned j=0;j<unsigned(n);++j) {
                    int choice=int(rnd(12+j)*habitatCount);
                    while(b.biomes&(1<<choice)) choice=(choice+1)%habitatCount;
                    b.biomes|=1<<choice;
                }
            }
            b.tint=!b.biomes ? Vec{.51,.78,1.} :
                b.biomes&((1<<1)|(1<<6)|(1<<11)) ? Vec{1.,.74,.47} :
                b.biomes&((1<<7)|(1<<18)) ? Vec{.73,.89,1.} : Vec{.47,.94,.82};
        }
    }
    return sys;
}
inline Planet bodyPlanet(const Planet& home,int index) {
    const auto spec=systemSpec(home);
    const auto& b=spec.bodies.at(index);
    Planet p=home;
    p.systemSeed=spec.bodies[0].seed;
    p.homeRadius=spec.bodies[0].radius;
    p.bodyIndex=index;
    p.seed=b.seed;
    p.radius=b.radius;
    p.biomeMask=b.biomes;
    p.lunar=b.kind==1;
    if(index || !home.allBiomes) p.weather=p.lunar ? 1 : 0;
    if(index || !home.allBiomes) {
        p.ocean=p.climate=p.basin=p.weathered=p.continents=true;
        p.legacyRanges=p.oldGroupedRanges=p.earlyRelief=p.regional=false;
    }
    if(index!=home.bodyIndex) p.terrain.reset();
    return p;
}
} // namespace skybox
