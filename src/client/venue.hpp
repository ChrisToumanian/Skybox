#pragma once
#include "world.hpp"
#include <algorithm>
#include <vector>

namespace skybox::show {
inline int channel(const Block& b) { return int(assets[b.finish/2].color >> 8 & 15); }
inline int cue(const Block& b) { return int(assets[b.finish/2].color >> 16 & 7); }
inline int tempo(const Block& b) {
    int bpm=int(assets[b.finish/2].color & 255);
    return bpm>=80 && bpm<=160 ? bpm : 120;
}
inline bool is(const Block& b,Role role) {
    return eventRole(b.finish/2)==role && assets[b.finish/2].ready;
}
// The closest desk on a matching channel controls the room. Resolve ties
// by persistent object ID so join order and region streaming cannot change it.
inline const Block* controller(const Blocks& blocks, Vec point,int ch=-1) {
    const Block* found=nullptr;
    double best=32.*32.;
    for (const auto& b:blocks) if (is(b,Console) && (ch<0 || ch==channel(b))) {
        double d=(point-b.center).length2();
        if (d<best || (d==best && found && b.id<found->id)) {
            found=&b; best=d;
        }
    }
    return found;
}
inline double beat(double seconds,int bpm) {
    return std::fmod(seconds*bpm/60.+64.,64.);
}
inline bool hasPad() {
    return std::any_of(assets.begin(),assets.end(),[](auto& a){return a.bytes && a.kind==Pad;});
}
inline void danceClock(Visitor& visitor,const Blocks& blocks) {
    if (!visitor.dance) return;
    const auto* desk=controller(blocks,visitor.foot);
    visitor.danceBeat=beat(visitor.clock,desk ? tempo(*desk) : 120);
    if (desk && (desk->finish&1)) visitor.dance=0;
}
struct Director {
    uint32_t selected=0;
    double start=0.;
    void toggle(uint32_t id,double now) {
        selected=selected==id ? 0 : id;
        start=now;
    }
    template<class T> void play(T& v,const Blocks& blocks) {
        if (!selected) return;
        const auto found=std::find_if(blocks.begin(),blocks.end(),[&](auto& b){
            return b.id==selected && is(b,Camera);
        });
        if (found==blocks.end() || (found->center-v.body.foot).length2()>100.) {selected=0;return;}
        std::vector<const Block*> route;
        for (auto& b:blocks) if(is(b,Camera) && channel(*found)==channel(b) &&
            (found->center-b.center).length2()<=48.*48.) route.push_back(&b);
        std::sort(route.begin(),route.end(),[](auto* a,auto* b){return a->id<b->id;});
        const auto first=std::find(route.begin(),route.end(),&*found)-route.begin();
        const auto* desk=controller(blocks,found->center,channel(*found));
        const double t=std::max(0.,v.seconds-start)*(desk?tempo(*desk):tempo(*found))/480.;
        auto i=(first+size_t(t))%route.size();
        auto& a=*route[i];auto& b=*route[(i+1)%route.size()];
        // Each camera is a keyframe. Cut, glide or pan for eight beats.
        const double f=t-floor(t), k=cue(a)==1 ? smooth(.03,.97,f) : 0.;
        auto eye=[](const Block& p){return p.center+p.axes.world({0.,.474,.51})*p.size;};
        Vec look=a.axes.z*(1.-k)+b.axes.z*k;
        if (look.length2()<.001) look=a.axes.z;
        if (cue(a)==2) look=look+a.axes.x*(.38*sin(f*6.283185307));
        auto local=v.body.axes.local(unit(look));
        v.yaw=atan2(local.x,-local.z);
        v.pitch=asin(std::clamp(local.y,-.99999,.99999));
        v.cameraOffset=eye(a)*(1.-k)+eye(b)*k-v.pivot();
        v.lens=.79-.095*smooth(0.,1.,f)*(1.-k);
    }
};
}
