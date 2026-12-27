#include "server/wildlife.hpp"
#include "client/wildlife_view.hpp"
#include <iostream>
#include <stdexcept>

using namespace skybox;
namespace {
void require(bool ok,const char* message) {
    if (!ok) throw std::runtime_error(message);
}
struct Watcher {
    Channel net;
    Body body;
    bool ready=true,watchesWild=false,watchesFish=true,watchesBiomes=false,sync=false;
    double wildNext=0.;
    Vec wildCenter{};
    std::unordered_map<unsigned,unsigned> seenWild;
};
std::string school(int kind,double rate,double alert) {
    std::ostringstream data;
    data<<"305 "<<rate<<" 1 .5 2.5 "<<alert<<" 8 0 0";
    for (int i=0;i<habitatCount;++i) data<<" 16777215";
    data<<" 1 1 0 "<<kind<<" | 4 4 .64 4.6";
    return data.str();
}
void study(Planet planet,Vec location,double rate,double alert,bool expectFish) {
    std::array<Watcher,3> peers;
    peers[2].watchesFish=false;
    Wildlife host;
    host.reset(school(13,rate,alert));
    for (auto& peer:peers) {
        peer.body.foot=location;
        host.subscribe(peer);
    }
    WildlifeView view;
    unsigned curves=0,escaping=0;
    for (int step=1;step<=140;++step) {
        host.tickNear(123456.+step*.1,planet,{},peers,{});
        require(peers[0].net.out==peers[1].net.out,"swimmers received different schools");
        require(peers[2].net.out.find("WILD_TYPE")==std::string::npos &&
                peers[2].net.out.find("WILD ")==std::string::npos,"fish leaked to an older client");
        std::istringstream data(peers[0].net.out);
        for (std::string line;std::getline(data,line);) {
            std::istringstream row(line);
            std::string key;
            row>>key;
            require(view.packet(key,row,planet),"invalid fish packet");
        }
        for (auto& peer:peers) peer.net.out.clear();
        require(view.models.size()==1 && view.models.front().kind==13,"missing fish model");
        require(view.animals.size()<=64,"unbounded fish population");
        if (!expectFish) require(view.animals.empty(),"spawn outside water or at zero density");
        for (const auto& [id,a]:view.animals) {
            if (a.bend.length2()>.0001) ++curves;
            Vec p=aquatic::position(a.from,a.to,a.bend,.5);
            require(p.length()<=planet.radius-.639 && p.length()>=planet.radius-4.601,
                    "fish outside depth interval");
            require(p.length()>surface(planet,unit(p)).length()+.20,"fish beached");
            if (a.duration>0 && (a.from-location).length()<alert &&
                (a.to-location).length()>(a.from-location).length()+.5 &&
                (a.to-a.from).length()/a.duration>2.) ++escaping;
        }
    }
    if (expectFish) {
        require(curves>0,"missing patrol curves");
        if (alert>0) require(escaping>0,"school did not flee");
    }
}
}
int main() {
    Planet planet;
    Vec deep{};
    for (int i=0;i<100;++i) {
        const Vec up=unit({cos(i*.44),.23,sin(i*.44)});
        if (sample(planet,up).height< -12.) {
            deep=up*(planet.radius-1.5);
            break;
        }
    }
    require(deep.length2()>1.,"missing deep ocean");
    study(planet,deep,8.,11.,true);
    study(planet,deep,0.,0.,false);
    study(planet,destination(planet,Region::Coast).foot,32.,0.,true);
    planet.ocean=false;
    study(planet,deep,32.,0.,false);
    std::cout<<"Fish tests passed\n";
}
