#pragma once
#include "net.hpp"
#include "fish.hpp"
#include <unordered_map>

namespace skybox {
struct WildlifeView {
    struct Part {
        Vec center, halfSize;
        unsigned color;
        int bone;
    };
    struct Model {
        double ears=1, tail=1;
        std::vector<Part> parts;
        int kind=0;
    };
    struct Animal {
        unsigned type, coat;
        Vec from, to;
        double start, duration, size, yaw, lift=0;
        Vec startNormal{}, endNormal{};
        Vec bend{};
        bool groundBird=false;
        double turn=0.;
        double facing(double clock) const {
            // The host sends each bound .12 s before takeoff. Pivot while
            // planted, then follow the exact transmitted heading in flight.
            return clock>=start ? yaw : yaw-turn*(1.-smooth(start-.12,start,clock));
        }
        // Terrain is static for a movement segment. Sample at the ends on
        // receipt so standing wildlife never queries heights every frame.
        void ground(const Planet& planet) {
            auto normal=[&](Vec p) {
                const auto frame=northFrame(unit(p));
                const double span=.245*size;
                auto slope=[&](Vec axis) {
                    const Vec step=axis*span;
                    return std::clamp((sample(planet,unit(p+step)).height-
                                       sample(planet,unit(p-step)).height)/(2.*span),-.86,.86);
                };
                return unit(frame.y-frame.x*slope(frame.x)-frame.z*slope(frame.z));
            };
            startNormal=normal(from);
            endNormal=(from-to).length2()<.01 ? startNormal : normal(to);
        }
    };
    std::vector<Model> models;
    std::unordered_map<unsigned,Animal> animals;
    bool packet(const std::string& key,std::istringstream& in,const Planet& planet) {
        if (key=="WILD_RESET") {
            models.clear();
            animals.clear();
            return true;
        }
        unsigned id;
        if (!(in>>id)) return false;
        if (key=="WILD_TYPE") {
            Model m;
            unsigned count;
            if (id!=models.size() || id>=64 || !(in>>m.ears>>m.tail>>count) ||
                !(m.ears>=.25 && m.ears<=3 && m.tail>=.25 && m.tail<=3 && count<=16)) return false;
            m.parts.resize(count);
            for (auto& p:m.parts)
                if (!(in>>p.center>>p.halfSize>>p.color>>p.bone) ||
                    !(p.center.length2()<=12. && p.halfSize.length2()<=12. &&
                      p.halfSize.x>0 && p.halfSize.y>0 && p.halfSize.z>0 && p.color<=0xffffff &&
                      p.bone>=0 && p.bone<=3)) return false;
            if (in>>std::ws && !in.eof() && (!(in>>m.kind) || m.kind<0 ||
                m.kind>=aquatic::modelCount || (m.kind && count))) return false;
            models.push_back(std::move(m));
            return true;
        }
        if (key=="WILD_DROP") {
            animals.erase(id);
            return true;
        }
        Animal a;
        if (key!="WILD" || !(in>>a.type>>a.coat>>a.from>>a.to>>a.start>>a.duration>>a.size>>a.yaw) ||
            !(id && a.type<models.size() && a.coat<=0xffffff && a.from.length()<planet.radius+planet.altitudeLimit() &&
              (a.to-a.from).length2()<64.*64. && a.start>=0. && a.duration>=0. && a.duration<=12. &&
              a.size>.1 && a.size<4 && fabs(a.yaw)<100. && animals.size()<512)) return false;
        const int kind=models[a.type].kind;
        if (aquatic::fish(kind)) {
            if (!planet.ocean || !(in>>a.bend) || !(a.bend.length2()<=1. &&
                (a.to-a.from).length2()<9. && a.from.length()<planet.radius && a.to.length()<planet.radius &&
                a.from.length()>planet.radius-65. && a.to.length()>planet.radius-65.)) return false;
        } else if (aquatic::bird(kind)) {
            if (!(in>>a.lift) || !(a.lift>=0. && a.lift<=24.)) return false;
            a.groundBird=a.to.length2()>1. &&
                a.to.length()-planet.radius-sample(planet,unit(a.to)).height<.16;
            if (a.groundBird && !a.lift) a.ground(planet);
        } else if (a.from.length2()>1. && a.to.length2()>1.) a.ground(planet);
        if (!kind && models[a.type].parts.empty() && a.duration>0.) {
            auto prev=animals.find(id);
            if (prev!=animals.end() && prev->second.type==a.type &&
                (prev->second.to-a.from).length2()<1.e-6)
                a.turn=std::remainder(a.yaw-prev->second.yaw,6.283185307179586);
        }
        animals[id]=a;
        return true;
    }
};
} // namespace skybox
