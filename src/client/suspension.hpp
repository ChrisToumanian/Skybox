#pragma once
#include "wheels.hpp"

namespace skybox {
// The simulation owns the rigid wheel plane, jumps and collisions. Integrate
// a sprung offset at each corner relative to that plane in model metres.
// Corner order matches the axle tags in Furniture: rear -X, +X, front -X, +X.
struct Suspension {
    struct Corner {
        double wheel=0., body=0., speed=0.;
    };
    std::array<Corner,4> corners{};
    std::array<double,4> ground{}, travel{};
    Vec velocity{}, lastProbe{};
    Block chassis{};
    double nextProbe=0.;
    bool falling=false;

    bool step(const Block& car,const Planet& planet,const Blocks& blocks,const Block* prev,
              const Body* driver,double clock,double dt,bool probe) {
        const Vec delta=prev ? car.center-prev->center : Vec{};
        if (!prev || !chassis.id || dt<0. || dt>.16 || delta.length2()>25.*car.size*car.size ||
            dot(car.axes.y,unit(car.center))<.31 || (driver && driver->carMotion.tipTicks)) {
            const bool changed=travel!=std::array<double,4>{};
            *this={};
            chassis=car;
            velocity=driver ? driver->velocity : Vec{};
            return changed;
        }
        if (dt==0.) return false;
        const int slot=car.finish/2;
        const bool trail=openCar(slot), truck=assets[slot].color==0x20232B;
        const double track=std::max(.3,assets[slot].half.x-.19);
        // The cab and sedan have offset bumpers. Match their baked axle
        // tags rather than assuming both wheel wells are equidistant.
        const bool cab=assets[slot].color==0xFFB01C;
        const double rear=trail?-1.244:truck?-1.493:cab?-1.583:-1.393;
        const double front=trail?1.339:truck?1.493:cab?1.566:1.376;
        const double bump=trail?.130:truck?.086:.061, droop=bump*(trail?1.27:1.36);
        const bool air=driver && driver->carMotion.airTicks;
        const auto before=travel;
        if (!probe || air) ground={};
        else if (clock>=nextProbe && (falling || (lastProbe-car.center).length2()>.0004)) {
            ground=tyreSupport(planet,car,blocks,track,rear,front);
            lastProbe=car.center;
            nextProbe=clock+(driver?.022:.050);
        }

        // A change of support velocity acts as an impulse on the sprung
        // mass. Filter replicated positions more heavily than local inputs.
        const Vec measured=driver ? driver->velocity : delta/dt;
        const Vec impulse=(measured-velocity)*(1.-exp(-dt*(driver?23.:9.)));
        velocity=velocity+impulse;
        const Vec change=car.axes.local(impulse)/car.size;
        const double heave=std::clamp(change.y,-1.65,1.65);
        const double pitch=std::clamp(change.z/dt,-13.,13.)*(trail?.0052:.0037);
        const double roll=std::clamp(change.x/dt,-12.,12.)*(trail?.0062:.0048);
        const double omega=trail?9.2:truck?10.8:12.4;
        // Semi-implicit integration with bounded substeps, softer rebound
        // on long-travel off-road suspension. No clock-driven idle bob.
        // The open 4x4 has separate damper rates for bump and rebound, rubber
        // bump stops and an anti-roll bar across each axle.
        const int steps=int(ceil(120.*dt));
        const double h=dt/steps;
        std::array<double,4> height{};
        if (!air) for (auto& c : corners) c.speed-=heave;
        // Interleave the corners, because the bar couples left and right.
        for (int k=0;k<steps;++k) {
            const auto was=corners;
            for (int i=0;i<4;++i) {
                auto& c=corners[i];
                const double support=air?-droop:std::clamp(ground[i],-droop,bump);
                const double load=(i<2?-pitch:pitch)+(i%2?roll:-roll);
                c.wheel+=(support-c.wheel)*(1.-exp(-h*(air?10.:52.)));
                const double target=air?0.:c.wheel+load;
                double damp=omega*1.24, force=0.;
                if (trail) {
                    // Positive when the body is closing on the wheel.
                    const double squash=c.wheel-c.body;
                    damp=omega*(c.speed<0.?.78:1.18);
                    force=-7.*omega*omega*std::min(0.,.075-squash);
                    const auto& a=was[i], & b=was[i^1];
                    force+=.14*omega*omega*((a.wheel-a.body)-(b.wheel-b.body));
                }
                c.speed+=h*((target-c.body)*omega*omega+force-c.speed*damp);
                c.body+=h*c.speed;
                if (c.body < -bump || c.body > droop) {
                    c.body=std::clamp(c.body,-bump,droop);
                    c.speed=0.;
                }
            }
        }
        for (int i=0;i<4;++i) {
            auto& c=corners[i];
            if (fabs(c.body)<.00015 && fabs(c.speed)<.001) c.body=c.speed=0.;
            if (fabs(c.wheel)<.00015) c.wheel=0.;
            height[i]=c.body;
        }
        falling=air;

        // Fit one rigid coach to all four springs. A diagonal rut can
        // articulate opposing wheels without twisting the body mesh.
        const double back=(height[0]+height[1])*.5, nose=(height[2]+height[3])*.5;
        const double dz=(nose-back)/(front-rear);
        const double dx=(height[1]+height[3]-height[0]-height[2])/(4.*track);
        const double lift=back-rear*dz;
        Block sprung=car;
        sprung.center=car.center+car.axes.y*(lift*car.size);
        sprung.axes=orient(unit(car.axes.world({-dx,1.,-dz})),car.axes.x);
        bool changed=(chassis.center-sprung.center).length2()>1.e-10 ||
                     (chassis.axes.y-sprung.axes.y).length2()>1.e-10;
        for (int i=0;i<4;++i) {
            const double body=lift+dx*(i%2?track:-track)+dz*(i<2?rear:front);
            travel[i]=std::clamp(corners[i].wheel-body,-droop,bump);
            changed|=fabs(before[i]-travel[i])>.00001;
        }
        chassis=sprung;
        return changed;
    }
};
} // namespace skybox
