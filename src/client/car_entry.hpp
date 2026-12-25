#pragma once
#include "renderer.hpp"

namespace skybox {
// A door opens only after the host has reserved the seat. The walking arc,
// duck into the cabin and hinge are visual. The server's pose is unchanged.
struct CarEntry {
    uint32_t id=0;
    bool entering=false;
    double start=0., walkTime=0., length=0.;
    static constexpr double swing=.91;
    Vec route[4]{};
    int count=0;

    bool active(double time) const { return id && time<start+walkTime+swing; }
    void begin(const Block& car,Vec standing,bool board,double time) {
        *this={};
        if (!automobile(car.finish/2)) return;
        Vec p=car.axes.local(standing-car.center), h=car.halfExtents();
        // If the driver's door is obstructed the host can choose another
        // exit, in which case never walk the character through the cabin.
        if (!board && (p.x<h.x || fabs(p.z)>.81*h.z)) return;
        id=car.id;
        entering=board;
        start=time;
        double x=h.x+.49, y=-h.y, z=copysign(h.z+.34,p.z);
        auto add=[&](Vec point) {
            if (count) length+=(point-route[count-1]).length();
            route[count++]=point;
        };
        add(p);
        if (p.x<h.x+.14) {
            if (p.x<0. && fabs(p.z)<h.z+.23) add({-x,y,z});
            add({x,y,z});
        }
        add({x,y,-.27});
        walkTime=std::clamp(length/4.25,.09,1.64);
    }
    void show(const Block& car,View& view,double time) const {
        double t=std::clamp(entering ? time-start : walkTime+swing-(time-start),0.,walkTime+swing);
        Vec camera=view.eye();
        auto& who=view.self;
        double walk=std::min(1.,t/walkTime), left=length*walk;
        Vec p=route[0],f={0.,0.,1.};
        for (int i=1; i<count; ++i) {
            Vec direction=route[i]-route[i-1];
            double d=direction.length();
            if (d<1.e-6) continue;
            f=direction*((entering?1.:-1.)/d);
            p=route[i-1]+direction*std::min(1.,left/d);
            left-=d;
            if (left<0.) break;
        }
        const double phase=(t-walkTime)/swing;
        double lower=smooth(.24,.76,phase);
        double turn=smooth(-.12,.32,phase);
        double slide=smooth(.31,.75,phase);
        view.doorId=id;
        view.doorAngle=1.04*smooth(-.05,.29,phase)*(1.-smooth(.71,1.,phase));
        Vec seat{.4,openCar(car.finish/2) ? -.14 : -.21,-.05};
        seat=seat*car.size;
        Vec hip=p+(seat-p)*slide;
        hip.y=mix(-car.halfExtents().y,seat.y,smooth(.05,.98,lower));
        who.foot=car.center+car.axes.world(p+(Vec{seat.x,p.y,seat.z}-p)*slide);
        who.seat=car.center+car.axes.world(hip)-who.foot;
        who.seatFront=car.axes.z;
        who.seatUp=who.groundNormal=car.axes.y;
        double angle=atan2(f.x,f.z)*(1.-turn)-.54*turn*(1.-lower);
        who.forward=car.axes.world({sin(angle),0.,cos(angle)});
        who.posture=1;
        who.bench=true;
        who.enclosed=!openCar(car.finish/2) && lower>.66;
        who.driving=lower>.97;
        who.movement=(1.-smooth(.74,1.,walk))*smooth(.0,.35,length);
        who.stride=(entering?1.:-1.)*length*walk*3.8;
        who.restAmount=lower;
        who.outfit&=~64;
        who.advance=1.;
        who.strafe=0.;
        who.air=0.;
        view.cameraOffset=camera-view.pivot();
    }
};
} // namespace skybox
