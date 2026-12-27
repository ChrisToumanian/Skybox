#include "client/wildlife_audio.hpp"
#include <iostream>
#include <stdexcept>
#include <set>
using namespace skybox;

namespace {
void require(bool ok,const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}
constexpr Vec right{1.,0.,0.};
WildlifeView fixture(int kind) {
    WildlifeView view;
    view.models.emplace_back();
    view.models[0].kind=kind;
    auto& animal=view.animals[7];
    animal.size=1.;
    animal.from=animal.to={1.,45002.,0.};
    return view;
}
int count(int kind,double x,bool water=false) {
    auto view=fixture(kind);
    WildlifeAudio sound;
    int n=0;
    std::set<int> phrases;
    double previous=-100.;
    for(int i=0;i<2400;++i) {
        double t=i*.1;
        auto cue=sound.sample(view,t,{x,45002.,0.},right,water);
        if (cue.clip<0) continue;
        require(cue.clip<17 && cue.gain>0 && cue.gain<.15 && cue.pitch>0. && cue.pitch<=2.,
                "invalid voice");
        require(t-previous>2.39,"calls piled up");
        require((x<1.)==(cue.pan>0.),"wrong direction");
        phrases.insert(cue.clip);
        previous=t;
        ++n;
    }
    if (kind==9 && n) require(phrases.size()==3,"songbird lost a phrase");
    return n;
}
}
int main() {
    WildlifeView catalogue;
    Planet world;
    for(int k=0;k<aquatic::modelCount;++k) {
        std::istringstream type(std::to_string(k)+" 1 1 0 "+std::to_string(k));
        require(catalogue.packet("WILD_TYPE",type,world),"built-in model rejected");
        if (k<aquatic::firstLand) continue;
        require(!aquatic::fish(k) && !aquatic::bird(k),"habitat mammal misclassified");
        // Land packets have neither the fish's bend vector nor the bird's lift.
        std::istringstream animal("7 "+std::to_string(k)+" 16777215 1 45002 0 1 45002 0 1 1 1 0");
        require(catalogue.packet("WILD",animal,world) && catalogue.animals.at(7).startNormal.length2()>.9,
                "habitat mammal lost its ground pose");
    }
    std::istringstream badType(std::to_string(aquatic::modelCount)+" 1 1 0 "+std::to_string(aquatic::modelCount));
    require(!catalogue.packet("WILD_TYPE",badType,world),"unknown model accepted");
    for(int k=0;k<aquatic::modelCount;++k) {
        if (aquatic::fish(k)) continue;
        require(count(k,0.)>0 && count(k,2.)>0,"missing nearby call");
        require(!count(k,90.) && !count(k,0.,true),"sound beyond habitat");
    }
    require(count(9,0.)>count(1,0.)*2,"songbird too quiet");
    auto view=fixture(11);
    auto& a=view.animals[7];
    a.duration=5.;
    a.start=1.;
    a.lift=6.;
    WildlifeAudio sound;
    for(int i=0;i<10;++i) sound.sample(view,i*.1,{0.,45002.,0.},right,false);
    auto cue=sound.sample(view,1.05,{0.,45002.,0.},right,false);
    require(cue.clip==17,"missing takeoff");
    require(sound.sample(view,1.21,{0.,45002.,0.},right,false).clip!=17,"doubled takeoff");
    auto fish=fixture(13);
    fish.animals[7].to.x=1.9;
    fish.animals[7].duration=1.;
    WildlifeAudio wet,dry;
    int heard=0;
    for (int i=0;i<300;++i) {
        fish.animals[7].start=double(i/10);
        auto hit=wet.sample(fish,i*.1,{0.,45002.,0.},right,true);
        if (hit.clip==18) ++heard;
        require(dry.sample(fish,i*.1,{0.,45002.,0.},right,false).clip<0,"fish audible on land");
    }
    require(heard>0 && heard<10,"invalid shoal audio rate");
    std::cout<<"Wildlife call timing, stereo direction, launch and water filters passed\n";
}
