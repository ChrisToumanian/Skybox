#pragma once
#include "wildlife_view.hpp"

namespace skybox {
// One voice budget for calls, a separate budget for short movement sounds.
// Poll at 10 Hz using the same world clock and interpolated positions as draw.
struct WildlifeAudio {
    struct Cue {
        int clip=-1;
        float gain=0., pitch=1., pan=0., cutoff=1.;
    };
    double last=-1., nextCall=0., nextMotion=0.;
    Cue sample(const WildlifeView& scene, double clock, Vec ear, Vec right, bool underwater) {
        if (clock<last || last<0. || clock-last>1.) {
            last=clock;
            nextCall=clock+1.;
            nextMotion=clock+.18;
            return {};
        }
        if (clock-last<.1) return {};
        double previous=last;
        last=clock;
        if (clock<nextCall && clock<nextMotion) return {};
        struct Voice {int first, variants; double range, interval, gain, pitch;};
        constexpr Voice calls[]={
            {0,1,9.,21.,.135,1.}, {1,1,24.,32.,.102,.91}, {2,1,43.,51.,.095,.64},
            {3,1,22.,39.,.064,1.15}, {4,1,26.,23.,.118,1.24}, {5,1,14.,14.,.123,.89},
            {6,1,21.,27.,.079,1.26}, {7,1,6.,26.,.064,.93}, {8,1,5.,16.,.072,1.32},
            {9,3,33.,7.,.108,1.}, {12,1,56.,18.,.071,.86}, {13,2,41.,10.,.074,1.},
            {15,2,34.,8.,.089,.86}
        };
        // The extra mammals have their own cadence, attenuation and tuning.
        // Reuse the existing bark, grunt, snort and chirp samples.
        constexpr Voice mammals[]={
            {4,1,19.,24.,.094,1.32}, {6,1,38.,42.,.107,.69},
            {1,1,31.,44.,.064,1.11}, {6,1,25.,28.,.075,1.17},
            {1,1,20.,24.,.081,1.36}, {6,1,33.,26.,.078,.96},
            {3,1,31.,49.,.089,.87}, {3,1,15.,27.,.06,1.29},
            {5,1,15.,21.,.074,.82}, {1,1,34.,53.,.088,.81}
        };
        static_assert(std::size(calls)==aquatic::first);
        static_assert(std::size(mammals)==aquatic::modelCount-aquatic::firstLand);
        Cue chosen;
        for (const auto& [id,a]:scene.animals) {
            int kind=scene.models[a.type].kind;
            bool fish=aquatic::fish(kind);
            if (fish!=underwater) continue;
            double elapsed=clock-a.start;
            double t=a.duration>0.?std::clamp(elapsed/a.duration,0.,1.):1.;
            Vec pos=aquatic::position(a.from,a.to,a.bend,t);
            bool flight=aquatic::bird(kind) && a.lift>0. && t<1.;
            if (flight) pos=pos+unit(pos)*(a.lift*4.*t*(1.-t));
            Vec offset=pos-ear;
            double d=offset.length();
            bool launch=flight && elapsed>=0. && elapsed<.28;
            Voice v=fish ? Voice{18,1,4.7,5.,.079,.84} :
                    aquatic::landMammal(kind) ? mammals[kind-aquatic::firstLand] :
                    launch ? Voice{17,1,12.,1.,.127,kind==9?1.38:.93} : calls[kind];
            if (d>=v.range) continue;
            bool motion=launch || fish;
            if (clock<(motion?nextMotion:nextCall)) continue;
            if (fish && (t>=1. || (a.to-a.from).length()<a.duration*.4)) continue;
            // Stagger nearby animals. A single id chooses one instant per
            // interval, with fresh jitter and a different phrase each time.
            double period=v.interval;
            auto cycle=unsigned(clock/period);
            unsigned seed=hash32(id*179u+cycle*8719u);
            double when=period*(cycle+.06+.88*double(seed&65535)/65536.);
            if (!launch && !(previous<when && when<=clock)) continue;
            if (flight && kind==9 && !launch) continue;
            double gain=v.gain*(1.-smooth(.06,1.,d/v.range))/(1.+1.55*d/v.range);
            if (gain<=std::max(.0015,double(chosen.gain))) continue;
            int clip=v.first+int((hash32(id)+cycle)%v.variants);
            double frequency=v.pitch*(.93+.15*((seed>>16)&255)/255.)/std::clamp(a.size,.86,1.14);
            chosen={clip,float(gain),float(frequency),float(.8*dot(offset,right)/std::max(d,.6)),
                    float(fish?.46:1.-.48*d/v.range)};
        }
        if (chosen.clip>=17) nextMotion=clock+(underwater?3.2:.85);
        else if (chosen.clip>=0) nextCall=clock+(chosen.clip>=9?2.4:3.3);
        return chosen;
    }
};
} // namespace skybox
