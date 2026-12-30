#pragma once
#include "orbit.hpp"

namespace skybox {
// A local spectator pose. Positions are absolute doubles, in the same frame
// as Body, but intentionally never used for MOVE, LOOK, picking or saving.
struct SkewCamera {
    Vec eye;
    Frame axes;
    double yaw, pitch;
    std::array<bool,256> held{};
    // The surface basis stays tangent to the planet for streaming. In
    // space, attitude instead represents the camera's inertial basis.
    std::optional<Frame> attitude;

    SkewCamera(Vec start, Frame frame, double azimuth, double elevation)
        : eye(start), axes(orient(unit(start),frame.x)), yaw(azimuth), pitch(elevation) {}

    static constexpr double vertical = 1.5707963267948966;
    Frame viewAxes() const {
        if (attitude) return *attitude;
        const Vec right=axes.world({cos(yaw),0,sin(yaw)});
        const Vec front=axes.forward(yaw,pitch);
        return {right,cross(right,front),front*-1.};
    }
    void setViewAxes(Frame frame) {
        attitude=orient(unit(frame.y),frame.x);
    }
    void bank(double angle) {
        const Frame f=*attitude;
        setViewAxes({f.x*cos(angle)-f.y*sin(angle),f.y*cos(angle)+f.x*sin(angle),f.z});
    }
    void look(int dx, int dy) {
        if (attitude) {
            // Rotate about the current screen axes, including upside down.
            // No yaw/pitch decomposition until we return to the ground.
            const Frame f=*attitude;
            const double az=dx*.00195, el=-dy*.00195;
            const Vec right=f.x*cos(az)+f.z*sin(az);
            const Vec back=f.z*cos(az)-f.x*sin(az);
            setViewAxes({right,f.y*cos(el)+back*sin(el),back*cos(el)-f.y*sin(el)});
            return;
        }
        yaw = std::remainder(yaw + dx*.00195, 4.*vertical);
        pitch = std::clamp(pitch - dy*.00195, -vertical, vertical);
    }

    void approachSurface(double fraction) {
        // Remove the bank over the remaining descent, without bending the
        // sight line. Looking straight down or up has no preferred horizon.
        const Vec front=attitude->z*-1.;
        Vec right=cross(front,axes.y);
        if (right.length2()<1.e-16) right=attitude->x;
        else right=unit(right);
        if (fraction>=1.) {
            yaw=atan2(dot(right,axes.z),dot(right,axes.x));
            pitch=asin(std::clamp(dot(front,axes.y),-1.,1.));
            attitude.reset();
        } else {
            bank(fraction*atan2(-dot(right,attitude->y),dot(right,attitude->x)));
        }
    }

    // Above all terrain, taper off the ground sample so crossing the top
    // of the height field doesn't cause a sudden change in speed.
    static double ground(const Planet& planet, Vec up, double altitude) {
        const double limit=planet.altitudeLimit();
        if (altitude>=2.*limit) return 0.;
        return sample(planet,up).height*(1.-smooth(limit,2.*limit,altitude));
    }

    // Returns active-world radii per second. Cruise at a consistent speed
    // across worlds, then approach at a fraction of the destination's scale.
    static double cruiseLimit(const SolarSystem& system,Vec position,bool boost) {
        double speed=12.*system.homeScale;
        auto approach=[&](const auto& body) {
            if (body.radius<=0.) return;
            const double gap=(position-body.center).length()-2.5*body.radius;
            speed=std::min(speed,.20*body.radius+.36*std::max(0.,gap));
        };
        approach(system.sun);
        approach(system.moon);
        for (int k=0;k<system.count;++k) approach(system.planets[k]);
        return speed*(boost ? 3. : 1.);
    }

    // Brake only the inward component. A near miss or a retreat should
    // still feel like free flight, including when using the boost key.
    static Vec gasApproach(Vec offset,Vec delta,double radius,double dt,bool boost) {
        const double r=offset.length();
        if (r>=1.35*radius || r<=0.) return delta;
        const Vec out=offset/r;
        const double speed=mix(boost ? .058 : .030,boost ? .60 : .20,
                               smooth(gasCloudTop,1.35,r/radius));
        const double inward=-dot(delta,out);
        return delta+out*std::max(0.,inward-speed*radius*dt);
    }

    void move(const Planet& planet,double seconds,double dt,
              int forward,int side,int rise,bool boost,int roll=0) {
        // Keep the familiar acceleration from the ground before cruise.
        const double rate=boost ? std::log1p(119.*planet.radius/42.)/20. : .30;
        const double base=boost ? 42.*rate : 9.;
        const auto band=orbitBand(planet);
        const int steps=std::clamp(int(std::ceil(dt/tick)),1,12);
        const double step=std::min(dt,.2)/steps;
        for (int i=0;i<steps;++i) {
            const double r=eye.length(), altitude=r-planet.radius;
            const Vec up=axes.y;
            const double space=smooth(band.start,band.end,altitude);
            if (space>0. && !attitude) setViewAxes(viewAxes());
            if (attitude && roll) bank(roll*vertical*step*space);
            const Frame camera=viewAxes();
            const Vec lift=up*(1.-space)+camera.y*space;
            const Vec direction=unit(camera.x*side+lift*rise-camera.z*forward);
            // The ocean is the altitude datum over deep water. Using
            // seabed depth here accelerates a shoreline crossing abruptly.
            const double surface=ground(planet,up,altitude);
            const double clearance=std::max(0.,altitude-(planet.ocean ? std::max(0.,surface) : surface));
            const double time=seconds-(steps-1-i)*step;
            // Integrate altitude-dependent speed analytically so a long
            // ascent reaches the same place at different refresh rates.
            const double exponent=rate*step*dot(direction,up);
            double distance=(base+rate*clearance)*step*
                            (std::abs(exponent)<1.e-8 ? 1. : std::expm1(exponent)/exponent);
            Vec delta=direction*distance;
            if (space>0.) {
                const auto system=solarSystem(planet,time);
                const double limit=cruiseLimit(system,eye/planet.radius,boost);
                distance=std::min(distance,limit*planet.radius*step);
                delta=gasApproach(eye-system.giant.center*planet.radius,direction*distance,
                                  system.giant.radius*planet.radius,step,boost);
            }
            // Near the ground, lateral motion follows the curvature. Beyond
            // the atmosphere all three movement axes are camera-relative.
            Vec next=eye+delta;
            const double radial=r+dot(direction,up)*distance;
            if (space<1.) next=unit(next)*mix(radial,next.length(),space);
            next=limitSkew(eye,next,planet,time);
            const Vec nextUp=unit(next);
            const double floor=planet.radius+ground(planet,nextUp,next.length()-planet.radius)+.65;
            eye=next.length()<floor ? nextUp*floor : next;
            // Parallel transport the local horizon without flipping at the
            // poles. Gradually release it as the orbital view takes over.
            const Frame before=axes;
            const double cosine=dot(up,nextUp);
            const Vec east=cosine>-.999999 ? axes.x-(up+nextUp)*(dot(axes.x,nextUp)/(1.+cosine)) : axes.x;
            axes=orient(nextUp,east);
            if (attitude && space<1.) {
                auto follow=[&](Vec v){return axes.world(before.local(v))*(1.-space)+v*space;};
                setViewAxes({follow(camera.x),follow(camera.y),{}});
            }
            const double after=smooth(band.start,band.end,eye.length()-planet.radius);
            if (attitude && after<=0.) approachSurface(1.);
            else if (attitude && after<space) approachSurface(1.-after/space);
            else if (!attitude && after>0.) setViewAxes(viewAxes());
        }
    }
};
} // namespace skybox
