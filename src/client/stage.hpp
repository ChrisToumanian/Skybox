#pragma once
#include "venue.hpp"
#include "bear_dance.hpp"
#include "gl.hpp"
#include <map>
namespace skybox::show {
struct Stage {
    std::vector<const Block*> fixtures, bears, desks;
    Stage(const Blocks& blocks,Vec eye) {
        for (auto& b:blocks) {
            int role=eventRole(b.finish/2);
            if (!role || !assets[b.finish/2].ready) continue;
            const double d=(b.center-eye).length2();
            if (role==Console && d<112.*112.) desks.push_back(&b);
            if (role==Bear && d<86.*86.) bears.push_back(&b);
            if ((role<=Uplight || role==Ball || role==Fog) && !(b.finish&1) && d<58.*58.)
                fixtures.push_back(&b);
        }
        auto trim=[eye](auto& list, size_t count) {
            auto less=[eye](auto a,auto b) {
                const double x=(a->center-eye).length2(),y=(b->center-eye).length2();
                return x==y ? a->id<b->id : x<y;
            };
            std::partial_sort(list.begin(),list.begin()+std::min(list.size(),count),list.end(),less);
            if (list.size()>count) list.resize(count);
        };
        trim(desks,8); trim(bears,80); trim(fixtures,64);
    }
    const Block* desk(const Block& b) const {
        const Block* result=nullptr;
        double distance=1024.;
        for (auto p:desks) if (channel(*p)==channel(b)) {
            const double d=(b.center-p->center).length2();
            if (d<distance || (result && d==distance && p->id<result->id)) {
                result=p; distance=d;
            }
        }
        return result;
    }
    void bind(const gl::Program& shader,const Chart& chart,double seconds,bool studio) const {
        auto send=[&](const char* name,int i,Vec v) {
            shader.set((std::string(name)+"["+std::to_string(i)+"]").c_str(),v);
        };
        int count=0;
        for (auto p:desks) {
            send("deskPos",count,chart.toLocal(p->center));
            send("deskState",count,{double(channel(*p)),double(1-(p->finish&1)),beat(seconds,tempo(*p))});
            ++count;
        }
        shader.set("deskCount",count);
        count=0;
        for (auto p:fixtures) {
            if (studio || count==10) break;
            const auto* master=desk(*p);
            if (master && (master->finish&1)) continue;
            const auto& b=*p;
            const int role=eventRole(b.finish/2);
            const double time=beat(seconds,tempo(master?*master:b)),phase=time*.785398163;
            const double t=phase+cue(b)*.785398163+((b.id%7)*.72);
            const double pulse=.55+.45*cos(time*6.283185307);
            double energy=role==Strobe ? pow(pulse,4.) : .55+.45*pulse;
            const double h=phase*.5+cue(b)*.785398163+(b.id%13)*2.39996323;
            Vec tint=role==Strobe ? Vec{.89,.91,1.} :
                Vec{.54+.46*cos(h),.50+.48*cos(h-2.094),.59+.41*cos(h+2.094)};
            double spread=.091;
            Vec axis{.72*sin(t),.75+.42*cos(t),1.};
            Vec offset{0,.08,.16};
            if (role==Beam) { spread=.052;axis={.47*cos(t),1.,.42}; }
            if (role==Laser) { spread=.009;axis={sin(t),.26+.18*cos(2.*t),1.}; }
            if (role==Strobe) { spread=.28;axis={0,.41,1.}; }
            if (role==Uplight) { spread=.33;axis={0,1.,.13};offset={0,.09,0}; }
            if (role==Ball) { spread=-1.;offset={0,-.09,0}; }
            if (role==Fog) { spread=-2.;offset={0,0,.26}; }
            send("stagePos",count,chart.toLocal(b.center+b.axes.world(offset)*b.size));
            send("stageAxis",count,chart.axes.local(b.axes.world(unit(axis))));
            send("stageTint",count,tint*energy);
            send("stageLens",count,{spread,b.size,t});
            ++count;
        }
        shader.set("stageCount",count);
    }
    // Keep the switched poses for the brief seated-to-standing blend.
    struct Pose { double stand=0.,last=0.; };
    template<class Bounds,class Clip> void animate(Mesh& mesh,const Chart& chart,const Clip& camera,double seconds,
                                     std::map<uint32_t,Pose>& poses,bool& shadow) const {
        for (auto it=poses.begin();it!=poses.end();) {
            if (seconds-it->second.last>2. || seconds<it->second.last) it=poses.erase(it);
            else ++it;
        }
        for (auto p:bears) {
            const Block& b=*p;
            Vec foot=chart.toLocal(b.center-b.axes.y*((assets[b.finish/2].half.y-.09)*b.size));
            Bounds bounds;
            bounds.include(foot,3.2*b.size);
            if (!camera.sees(bounds)) continue;
            const auto* controller=desk(b);
            bool on=!(b.finish&1) && (!controller || !(controller->finish&1));
            auto& state=poses.try_emplace(b.id,Pose{double(on),seconds}).first->second;
            const double dt=std::clamp(seconds-state.last,0.,.16);
            state.last=seconds;
            state.stand=std::clamp(state.stand+(on ? dt : -dt)*1.66,0.,1.);
            const double dist=(foot-camera.origin).length()/b.size;
            const double time=beat(seconds,tempo(controller?*controller:b));
            const double amount=smooth(0.,1.,state.stand);
            double step=amount<1. ? -1.56+amount*1.5 : fmod(time+cue(b)*8.,40.);
            concert::pose(mesh,foot,chart.axes.local(b.axes.z),chart.axes.local(b.axes.y),
                b.size,dist,step,int(b.id%65536),amount,1.,true,0.);
            if (dist<16) shadow=true;
        }
    }
};
}
