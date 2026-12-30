#pragma once
#include "world.hpp"

namespace skybox::ocean {
// Positions in MOVE, BOARD and the world journal are water-relative. Resolve
// the surface at the synchronized simulation time, including for a stationary
// boat. Never integrate heave into a saved transform or a prediction replay.
constexpr double crestLimit=3.048; // 20 ft from trough to crest
constexpr double tau=6.283185307179586;
inline double exposure(const Sample& s) {
    return smooth(.25,12.,-s.height)*(1.-.97*s.river);
}
inline double amplitude(double open,double energy) {
    return mix(.048,crestLimit,energy)*mix(.067,1.,open);
}
struct Wave {
    Vec k;
    double phase;
    // Split the large world-space dot product before sending floats to GL.
    // Local x,z lie on the chart. The shader restores spherical sag along y.
    Vec local(Frame axes,Vec origin) const {
        return {dot(k,axes.x),dot(k,axes.z),remainder(dot(k,origin)+phase,tau)};
    }
};
struct Sea {
    double radius, energy;
    Wave a,b,c;
    Sea(const Planet& p,double seconds):radius(p.radius) {
        // Two incommensurate swell trains build and die down over minutes.
        // Each world has its own sequence. Changing time of day or weather
        // cannot discontinuously change a wave under a rider's feet.
        auto phase=[&](unsigned id,double rate) {
            return remainder(hash32(p.seed+id)*(tau/4294967296.)+seconds*rate,tau);
        };
        energy=smooth(-.63,.91,.68*sin(phase(733,.047))+.32*sin(phase(734,.073)));
        a={{.058,.031,-.021},phase(735,.81)};
        b={{-.034,.072,.048},phase(736,-.953)};
        c={{.049,-.032,.123},phase(737,1.157)};
    }
    double wave(Vec position) const {
        const Vec at=unit(position)*radius;
        return .55*sin(dot(at,a.k)+a.phase)+.29*sin(dot(at,b.k)+b.phase)
               +.16*sin(dot(at,c.k)+c.phase);
    }
    double height(Vec position,const Sample& s) const {
        return wave(position)*amplitude(exposure(s),energy);
    }
    double swimmer(Vec foot,const Planet& p) const {
        // The swim and jump solvers work in a moving water frame. Fade
        // orbital motion out at diving depth and before reaching the bed.
        const double depth=radius-foot.length();
        if(depth>8. || depth < -2.) return 0.;
        const auto site=sample(p,unit(foot));
        const double scale=1.-smooth(1.6,8.,depth);
        const double lift=height(foot,site)*scale;
        return std::max(lift,std::min(0.,site.height+depth));
    }
    Block floatHull(Block boat,const Planet& p,double fade=1.) const {
        const Vec at=boat.center, up=unit(at);
        if(fabs(at.length()-radius-canoeFreeboard*boat.size)>.15 ||
           dot(boat.axes.y,up)<.995 || fade<=0.) return boat;
        const auto s=sample(p,up);
        const double strength=fade*amplitude(exposure(s),energy);
        auto half=boat.halfExtents();
        // Sample across the hull so it bridges short chop. The heave and
        // tilt are evaluated once for all seats, without banking the head.
        auto grade=[&](Vec axis,double extent) {
            double span=std::clamp(extent,.65,6.);
            return strength*(wave(at+axis*span)-wave(at-axis*span))/(2.*span);
        };
        const double roll=grade(boat.axes.x,half.x);
        const double pitch=grade(boat.axes.z,half.z);
        boat.axes=orient(unit(up-boat.axes.x*roll-boat.axes.z*pitch),boat.axes.x+up*roll);
        boat.center=at+up*(wave(at)*strength);
        return boat;
    }
};
}
