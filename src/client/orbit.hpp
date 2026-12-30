#pragma once
#include "environment.hpp"
#include "solar.hpp"

namespace skybox {
struct SolarSystem {
    struct Sphere {
        Vec center;
        double radius=0.;
        int index=-1, kind=0;
        Frame axes{};
    };
    Sphere sun, moon, giant;
    Frame celestial;
    std::array<Sphere,5> planets{};
    int count=0;
    double homeScale=1., limit=3000.;
    const Sphere& other(int row) const { return row ? planets[row-1] : moon; }
};
// All ephemerides are computed in double precision before conversion to the
// current surface chart. No saved position ever contains a solar-system offset.
inline SolarSystem solarSystem(const Planet& p,double seconds) {
    SolarSystem sys;
    const auto spec=systemSpec(p);
    const double hour=hourAt(p,seconds);
    const Vec sun=sunlight(hour)*600.;
    const Vec outward=unit(sun)*-1., side=unit(cross({0,1,0},outward));
    const Vec pole=cross(outward,side);
    std::array<Vec,7> pos{};
    std::array<Frame,7> axes{};
    for(int i=1;i<spec.count;++i) {
        const auto& b=spec.bodies[i];
        double a=b.phase+seconds*(i==1 ? .000077 : .000009*(std::pow(600./b.orbit,1.5)-1.));
        Vec d=outward*cos(a)+(side*cos(b.inclination)+pole*sin(b.inclination))*sin(a);
        pos[i]=(i==1 ? Vec{} : sun)+d*b.orbit;
        if (i==1) {
            // The same geographic meridian always faces home.
            Vec z=d*-1., x=unit(cross(pole,z));
            axes[i]={x,cross(z,x),z};
        }
    }
    const int here=p.bodyIndex;
    const auto frame=axes[here];
    // The stars have no parallax. Carry one system-wide sky into every
    // body's axes, including the rotating frame of the locked companion.
    const double rotation=hour*solarRad;
    const double c=cos(rotation), s=sin(rotation);
    sys.celestial={frame.local({c,0,s}),frame.local({0,1,0}),frame.local({-s,0,c})};
    sys.homeScale=spec.bodies[0].radius/p.radius;
    sys.limit=3000.*sys.homeScale;
    auto offset=[&](Vec v){ return frame.local(v-pos[here])*sys.homeScale; };
    sys.sun={offset(sun),spec.sunRadius/p.radius};
    for(int i=0;i<spec.count;++i) if(i!=here) {
        const auto& b=spec.bodies[i];
        const auto a=axes[i];
        SolarSystem::Sphere body{offset(pos[i]),b.radius/p.radius,i,b.kind,
            {frame.local(a.x),frame.local(a.y),frame.local(a.z)}};
        if (i==(here==0 ? 1 : 0)) sys.moon=body;
        else sys.planets[sys.count++]=body;
        if (b.kind==2) sys.giant=body;
    }
    return sys;
}
// Distances in giant radii. The visible cloud tops are at 1.0. Give
// the camera a short trip through the opaque deck before respawning.
constexpr double gasCloudTop=1.02, gasRespawn=.95, gasGuard=.93;
static_assert(gasGuard<gasRespawn && gasRespawn<1. && gasCloudTop>1.);
inline double gasCloudDepth(double range) {
    return 1.-smooth(1.,gasCloudTop,range);
}
inline double gasDiveRange(double seconds) {
    return 1.+2.6*exp(-seconds*.65)-seconds*.008;
}
inline Vec limitSkew(Vec previousEye,Vec nextEye,const Planet& p,double seconds) {
    const auto system=solarSystem(p,seconds);
    Vec from=previousEye/p.radius, to=nextEye/p.radius;
    if (!std::isfinite(to.length2())) return previousEye;
    // A common sun-centred perimeter survives a change of reference body.
    const Vec radial=to-system.sun.center;
    if (radial.length2()>system.limit*system.limit)
        to=system.sun.center+unit(radial)*system.limit;
    for (int i=-1;i<=system.count;++i) {
        const auto& body=i<0 ? system.sun : system.other(i);
        // Stop at the tangent plane of the swept camera, preserving the
        // sideways component for orbiting. A boost step cannot cross a moon.
        const double keep=body.radius*(i<0 ? 2.5 : body.kind==2 ? gasGuard : 1.12);
        const Vec delta=to-from, offset=from-body.center;
        const double len2=delta.length2();
        const double t=std::clamp(-dot(offset,delta)/std::max(len2,1.e-20),0.,1.);
        const double closest=(offset+delta*t).length2();
        if (closest>=keep*keep) continue;
        if (offset.length2()>=keep*keep && len2>1.e-20) {
            const double contact=t-sqrt((keep*keep-closest)/len2);
            const Vec normal=unit(offset+delta*std::max(0.,contact));
            to=to+normal*std::max(0.,keep-dot(to-body.center,normal));
        }
        // The shared sky can also advance while the camera stands still.
        const Vec away=to-body.center;
        if (away.length2()<keep*keep)
            to=body.center+(away.length2()>1.e-20 ? unit(away) : unit(body.center)*-1.)*keep;
    }
    return to*p.radius;
}
struct OrbitBand { double start, end; };
inline OrbitBand orbitBand(const Planet& p) {
    // Stay clear of walkable summits even on tiny worlds. Keep the outer
    // edge within the regular landscape's useful depth range on ascent.
    if (p.largeWorld()) return {9800.,std::min(46000.,15000.+.009*p.radius)};
    // Small-world terrain scales down below a 4 km radius. Bring the
    // cloud crossing down too, keeping headroom over scaled summits.
    const double small=std::min(1.,p.radius/2000.);
    return {std::clamp(.012*p.radius,265.*small,780.),std::clamp(.075*p.radius,465.*small,3800.)};
}
} // namespace skybox
